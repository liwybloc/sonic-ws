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

use crate::{codec::*, memory::*, transport::*, value::*};
use std::ptr::{null, null_mut};

fn ok(status: i32) {
    assert_eq!(status, 0, "{}", unsafe { std::ffi::CStr::from_ptr(crate::error::swb_last_error()) }.to_string_lossy());
}

#[test]
fn codec_roundtrip() {
    unsafe {
        let mut schema = null_mut();
        let field = Field { kind: 9, min: 3, max: 3, enum_values: null() };
        ok(swb_schema_create(b"movement".as_ptr(), 8, &field, 1, 0, 0, &mut schema));
        let values = [10_i64, -20, 300];
        let mut input = null_mut();
        ok(swb_array_i64(values.as_ptr(), values.len(), &mut input));
        let mut bytes = null_mut();
        ok(swb_encode(schema, input, &mut bytes));
        let (mut data, mut len) = (null(), 0);
        ok(swb_buffer_view(bytes, &mut data, &mut len));
        let mut decoded = null_mut();
        ok(swb_decode(schema, data, len, &mut decoded));
        let mut output = [0_i64; 3];
        ok(swb_array_copy_i64(decoded, output.as_mut_ptr(), output.len()));
        assert_eq!(output, values);
        assert_ne!(swb_validate(schema, [0x80_u8].as_ptr(), 1), 0);
        swb_value_free(decoded); swb_buffer_free(bytes); swb_value_free(input); swb_schema_free(schema);
    }
}

#[test]
fn compressed_batch_roundtrip() {
    unsafe {
        let mut batch = null_mut(); ok(swb_value_array(&mut batch));
        let mut part = null_mut(); ok(swb_value_bytes(b"hello".as_ptr(), 5, &mut part));
        ok(swb_array_push(batch, part)); swb_value_free(part);
        let mut encoded = null_mut(); ok(swb_batch_encode(batch, 1, &mut encoded));
        let (mut data, mut len) = (null(), 0); ok(swb_buffer_view(encoded, &mut data, &mut len));
        let mut decoded = null_mut(); ok(swb_batch_decode(data, len, 1, 2, 1024, &mut decoded));
        let mut item = null_mut(); ok(swb_array_get(decoded, 0, &mut item));
        ok(swb_value_view(item, &mut data, &mut len)); assert_eq!(std::slice::from_raw_parts(data, len), b"hello");
        swb_value_free(item); swb_value_free(decoded); swb_buffer_free(encoded); swb_value_free(batch);
    }
}

#[test]
fn websocket_loopback() {
    let options = Options { max_message_bytes: 4096, queue_capacity: 8, handshake_timeout_ms: 5000 };
    unsafe {
        let mut listener = null_mut();
        ok(swb_listen(b"127.0.0.1:0".as_ptr(), 11, &options, &mut listener));
        let mut addr = null_mut(); ok(swb_listener_address(listener, &mut addr));
        let (mut data, mut len) = (null(), 0); ok(swb_buffer_view(addr, &mut data, &mut len));
        let url = format!("ws://{}", std::str::from_utf8(std::slice::from_raw_parts(data, len)).unwrap());
        swb_buffer_free(addr);
        let client = std::thread::spawn(move || {
            let mut socket = null_mut(); ok(swb_connect(url.as_ptr(), url.len(), &options, &mut socket));
            ok(swb_send(socket, 1, b"hello".as_ptr(), 5));
            let mut e = null_mut(); ok(swb_poll(socket, 5000, &mut e));
            let (mut kind, mut code, mut data, mut len) = (0, 0, null(), 0);
            ok(swb_event_view(e, &mut kind, &mut code, &mut data, &mut len));
            assert_eq!(kind, 1); assert_eq!(std::slice::from_raw_parts(data, len), b"hello");
            swb_event_free(e); ok(swb_close(socket, 1000, null(), 0));
            let mut closed = null_mut(); ok(swb_poll(socket, 5000, &mut closed));
            ok(swb_event_view(closed, &mut kind, &mut code, &mut data, &mut len));
            assert_eq!(kind, 3); assert_eq!(code, 1000);
            swb_event_free(closed); swb_socket_free(socket);
        });
        let mut server = null_mut(); ok(swb_accept(listener, 5000, &mut server));
        let mut event = null_mut(); ok(swb_poll(server, 5000, &mut event));
        let (mut kind, mut code, mut data, mut len) = (0, 0, null(), 0);
        ok(swb_event_view(event, &mut kind, &mut code, &mut data, &mut len));
        assert_eq!(kind, 1); assert_eq!(std::slice::from_raw_parts(data, len), b"hello");
        ok(swb_send(server, kind, data, len)); swb_event_free(event);
        client.join().unwrap(); swb_socket_free(server); swb_listener_free(listener);
    }
}
