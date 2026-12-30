/*
 * Copyright (c) 2026 Lily (liwybloc)
 *
 * Licensed for personal, non-commercial use only.
 * Commercial use, redistribution, sublicensing, sale, rental, lease,
 * or inclusion in a paid product or service is prohibited without prior
 * written permission from the copyright holder.
 *
 * See the LICENSE file in the project root for the full license terms.
 *
 * License-Identifier: LicenseRef-Lily-Personal-NonCommercial-2026
 */

use std::{borrow::Cow, sync::{Arc, Mutex, OnceLock, atomic::{AtomicBool, Ordering}}, time::Duration};
use futures_util::{SinkExt, StreamExt};
use tokio::{io::{AsyncRead, AsyncWrite}, net::TcpListener, runtime::{Builder, Runtime}, sync::mpsc, task::JoinHandle, time::timeout};
use tokio_tungstenite::{WebSocketStream, accept_async_with_config, connect_async_with_config,
    tungstenite::{Message, protocol::{WebSocketConfig, CloseFrame, frame::coding::CloseCode}}};
use crate::{error::{guard, invalid, io, Result, IO, TIMEOUT, AGAIN, CLOSED},
    memory::{get, owned, release, slice, text, write, Buffer}};

static RUNTIME: OnceLock<std::result::Result<Runtime, String>> = OnceLock::new();
fn runtime() -> Result<&'static Runtime> {
    RUNTIME.get_or_init(|| Builder::new_multi_thread().enable_all().build().map_err(|e| e.to_string()))
        .as_ref().map_err(|e| (IO, e.clone()))
}
fn duration(ms: u32) -> Duration { Duration::from_millis(u64::from(ms)) }
const WRITE_TIMEOUT: Duration = Duration::from_secs(10);

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Options { pub(crate) max_message_bytes: usize, pub(crate) queue_capacity: u32, pub(crate) handshake_timeout_ms: u32 }
impl Options {
    fn check(self) -> Result<Self> {
        if self.max_message_bytes == 0 || self.max_message_bytes > 64 * 1024 * 1024 ||
            self.queue_capacity == 0 || self.queue_capacity > 1024 ||
            self.max_message_bytes.saturating_mul(self.queue_capacity as usize) > 128 * 1024 * 1024 ||
            self.handshake_timeout_ms == 0 || self.handshake_timeout_ms > 120_000 {
            return Err(invalid("invalid transport limits"));
        }
        Ok(self)
    }
    fn config(self) -> WebSocketConfig {
        let mut config = WebSocketConfig::default();
        config.max_message_size = Some(self.max_message_bytes);
        config.max_frame_size = Some(self.max_message_bytes);
        config.max_write_buffer_size = self.max_message_bytes + config.write_buffer_size + 1024;
        config
    }
}

pub struct Listener { socket: TcpListener, options: Options }
pub struct Event { kind: u32, code: u16, data: Vec<u8> }
impl Event {
    fn binary(data: Vec<u8>) -> Self { Self { kind: 1, code: 0, data } }
    fn text(data: String) -> Self { Self { kind: 2, code: 0, data: data.into_bytes() } }
    fn closed(code: u16, data: Vec<u8>) -> Self { Self { kind: 3, code, data } }
    fn error(e: impl std::fmt::Display) -> Self { Self { kind: 4, code: 0, data: e.to_string().into_bytes() } }
}
enum Command { Send(Message), Close(Message) }
pub struct Socket {
    tx: mpsc::Sender<Command>,
    rx: Mutex<mpsc::Receiver<Event>>,
    terminal: Arc<Mutex<Option<Event>>>,
    closing: AtomicBool,
    task: JoinHandle<()>,
    options: Options,
}
impl Drop for Socket { fn drop(&mut self) { self.task.abort(); } }

async fn send<S: AsyncRead + AsyncWrite + Unpin>(ws: &mut WebSocketStream<S>, message: Message) -> std::result::Result<(), Event> {
    match timeout(WRITE_TIMEOUT, ws.send(message)).await {
        Ok(Ok(())) => Ok(()), Ok(Err(e)) => Err(Event::error(e)), Err(_) => Err(Event::error("WebSocket write timed out")),
    }
}
async fn flush<S: AsyncRead + AsyncWrite + Unpin>(ws: &mut WebSocketStream<S>) -> std::result::Result<(), Event> {
    match timeout(WRITE_TIMEOUT, ws.flush()).await {
        Ok(Ok(())) => Ok(()), Ok(Err(e)) => Err(Event::error(e)), Err(_) => Err(Event::error("WebSocket flush timed out")),
    }
}
fn peer_close(frame: Option<CloseFrame<'_>>) -> Event {
    match frame { Some(f) => Event::closed(u16::from(f.code), f.reason.into_owned().into_bytes()), None => Event::closed(1005, vec![]) }
}
async fn pump<S: AsyncRead + AsyncWrite + Unpin>(mut ws: WebSocketStream<S>,
    commands: &mut mpsc::Receiver<Command>, events: &mpsc::Sender<Event>) -> Event {
    loop {
        tokio::select! {
            command = commands.recv() => match command {
                Some(Command::Send(message)) => if let Err(e) = send(&mut ws, message).await { return e; },
                Some(Command::Close(message)) => {
                    if let Err(e) = send(&mut ws, message).await { return e; }
                    return match timeout(WRITE_TIMEOUT, async {
                        loop {
                            match ws.next().await {
                                Some(Ok(Message::Close(frame))) => { let event = peer_close(frame); let _ = flush(&mut ws).await; return event; }
                                Some(Err(e)) => return Event::error(e),
                                None => return Event::closed(1006, vec![]),
                                _ => {}
                            }
                        }
                    }).await { Ok(event) => event, Err(_) => Event::error("close handshake timed out") };
                }
                None => return Event::closed(1006, vec![]),
            },
            message = ws.next() => {
                let event = match message {
                    Some(Ok(Message::Binary(bytes))) => Event::binary(bytes),
                    Some(Ok(Message::Text(s))) => Event::text(s),
                    Some(Ok(Message::Close(frame))) => { let event = peer_close(frame); let _ = flush(&mut ws).await; return event; }
                    Some(Ok(Message::Ping(_))) => { if let Err(e) = flush(&mut ws).await { return e; } continue; }
                    Some(Ok(_)) => continue,
                    Some(Err(e)) => return Event::error(e),
                    None => return Event::closed(1006, vec![]),
                };
                // Never silently discard a reliable inbound message. Saturation terminates the transport.
                if events.try_send(event).is_err() { return Event::error("inbound queue full or receiver gone"); }
            }
        }
    }
}
fn start<S: AsyncRead + AsyncWrite + Unpin + Send + 'static>(rt: &Runtime, ws: WebSocketStream<S>, options: Options) -> Socket {
    let (tx, mut commands) = mpsc::channel(options.queue_capacity as usize);
    let (events, rx) = mpsc::channel(options.queue_capacity as usize);
    let terminal = Arc::new(Mutex::new(None));
    let end = terminal.clone();
    let task = rt.spawn(async move {
        let result = pump(ws, &mut commands, &events).await;
        commands.close();
        if let Ok(mut slot) = end.lock() { *slot = Some(result); }
        // Closing the event sender publishes terminal state after queued messages.
        drop(events);
    });
    Socket { tx, rx: Mutex::new(rx), terminal, closing: AtomicBool::new(false), task, options }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_listen(address: *const u8, len: usize, options: *const Options, out: *mut *mut Listener) -> i32 {
    guard(|| unsafe {
        let options = (*get(options)?).check()?;
        let address = text(address, len)?;
        let socket = runtime()?.block_on(async {
            timeout(duration(options.handshake_timeout_ms), TcpListener::bind(address)).await
                .map_err(|_| (TIMEOUT, "bind timed out".into()))?.map_err(io)
        })?;
        owned(out, Listener { socket, options })
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_listener_address(p: *const Listener, out: *mut *mut Buffer) -> i32 {
    guard(|| unsafe { owned(out, Buffer(get(p)?.socket.local_addr().map_err(io)?.to_string().into_bytes())) })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_listener_free(p: *mut Listener) {
    let _ = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| unsafe { release(p) }));
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_accept(p: *const Listener, wait_ms: u32, out: *mut *mut Socket) -> i32 {
    guard(|| unsafe {
        if out.is_null() { return Err(invalid("null socket output")); }
        let listener = get(p)?;
        let rt = runtime()?;
        let ws = rt.block_on(async {
            let (stream, _) = timeout(duration(wait_ms), listener.socket.accept()).await
                .map_err(|_| (TIMEOUT, "accept timed out".into()))?.map_err(io)?;
            stream.set_nodelay(true).map_err(io)?;
            timeout(duration(listener.options.handshake_timeout_ms), accept_async_with_config(stream, Some(listener.options.config()))).await
                .map_err(|_| (TIMEOUT, "upgrade timed out".into()))?.map_err(io)
        })?;
        owned(out, start(rt, ws, listener.options))
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_connect(url: *const u8, len: usize, options: *const Options, out: *mut *mut Socket) -> i32 {
    guard(|| unsafe {
        if out.is_null() { return Err(invalid("null socket output")); }
        let options = (*get(options)?).check()?;
        let url = text(url, len)?;
        let rt = runtime()?;
        let (ws, _) = rt.block_on(async {
            timeout(duration(options.handshake_timeout_ms), connect_async_with_config(url, Some(options.config()), true)).await
                .map_err(|_| (TIMEOUT, "connect timed out".into()))?.map_err(io)
        })?;
        owned(out, start(rt, ws, options))
    })
}
fn reserve_error<T>(e: mpsc::error::TrySendError<T>) -> crate::error::Failure {
    match e { mpsc::error::TrySendError::Full(_) => (AGAIN, "outbound queue full".into()),
        mpsc::error::TrySendError::Closed(_) => (CLOSED, "socket closed".into()) }
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_send(p: *const Socket, kind: u32, data: *const u8, len: usize) -> i32 {
    guard(|| unsafe {
        let socket = get(p)?;
        if socket.closing.load(Ordering::Acquire) { return Err((CLOSED, "socket closing".into())); }
        if len > socket.options.max_message_bytes { return Err(invalid("message exceeds configured limit")); }
        let permit = socket.tx.try_reserve().map_err(reserve_error)?;
        let message = match kind { 1 => Message::Binary(slice(data, len)?.to_vec()),
            2 => Message::Text(text(data, len)?.to_owned()), _ => return Err(invalid("invalid message kind")) };
        permit.send(Command::Send(message));
        Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_close(p: *const Socket, code: u16, reason: *const u8, len: usize) -> i32 {
    guard(|| unsafe {
        let socket = get(p)?;
        if len > 123 || !matches!(code, 1000..=1003 | 1007..=1011 | 3000..=4999) { return Err(invalid("invalid close code or reason length")); }
        let reason = text(reason, len)?.to_owned();
        if socket.closing.load(Ordering::Acquire) { return Err((CLOSED, "socket closing".into())); }
        let permit = socket.tx.try_reserve().map_err(reserve_error)?;
        socket.closing.store(true, Ordering::Release);
        permit.send(Command::Close(Message::Close(Some(CloseFrame { code: CloseCode::from(code), reason: Cow::Owned(reason) }))));
        Ok(())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_poll(p: *const Socket, wait_ms: u32, out: *mut *mut Event) -> i32 {
    guard(|| unsafe {
        if out.is_null() { return Err(invalid("null event output")); }
        let socket = get(p)?;
        let mut rx = socket.rx.lock().map_err(io)?;
        let event = if wait_ms == 0 {
            match rx.try_recv() { Ok(event) => Some(event), Err(mpsc::error::TryRecvError::Empty) => return Err((AGAIN, "no event ready".into())),
                Err(mpsc::error::TryRecvError::Disconnected) => None }
        } else {
            runtime()?.block_on(async { timeout(duration(wait_ms), rx.recv()).await })
                .map_err(|_| (TIMEOUT, "event wait timed out".into()))?
        };
        let event = match event { Some(e) => e, None => socket.terminal.lock().map_err(io)?.take()
            .ok_or_else(|| (CLOSED, "socket closed".into()))? };
        owned(out, event)
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_event_view(p: *const Event, kind: *mut u32, code: *mut u16, data: *mut *const u8, len: *mut usize) -> i32 {
    guard(|| unsafe {
        if kind.is_null() || code.is_null() || data.is_null() || len.is_null() { return Err(invalid("null event view output")); }
        let e = get(p)?;
        write(kind, e.kind)?; write(code, e.code)?; write(data, e.data.as_ptr())?; write(len, e.data.len())
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_event_free(p: *mut Event) { let _ = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| unsafe { release(p) })); }
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_socket_free(p: *mut Socket) { let _ = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| unsafe { release(p) })); }
