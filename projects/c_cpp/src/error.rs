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

use std::{cell::RefCell, ffi::{CString, c_char}, panic::{AssertUnwindSafe, catch_unwind}};

pub(crate) const OK: i32 = 0;
pub(crate) const INVALID: i32 = 1;
pub(crate) const TYPE: i32 = 2;
pub(crate) const CODEC: i32 = 3;
pub(crate) const PANIC: i32 = 4;
pub(crate) const IO: i32 = 5;
pub(crate) const TIMEOUT: i32 = 6;
pub(crate) const AGAIN: i32 = 7;
pub(crate) const CLOSED: i32 = 8;
pub(crate) fn io(e: impl std::fmt::Display) -> Failure { (IO, e.to_string()) }
pub(crate) type Failure = (i32, String);
pub(crate) type Result<T> = std::result::Result<T, Failure>;

thread_local! {
    static LAST_ERROR: RefCell<CString> = RefCell::new(CString::default());
}

pub(crate) fn invalid(message: &str) -> Failure { (INVALID, message.into()) }
pub(crate) fn wrong_type(message: &str) -> Failure { (TYPE, message.into()) }
pub(crate) fn codec(error: impl std::fmt::Display) -> Failure { (CODEC, error.to_string()) }

fn record(message: &str) {
    let message = message.replace('\0', "\\0");
    LAST_ERROR.with(|slot| *slot.borrow_mut() = CString::new(message).unwrap_or_default());
}

pub(crate) fn guard(f: impl FnOnce() -> Result<()>) -> i32 {
    match catch_unwind(AssertUnwindSafe(f)) {
        Ok(Ok(())) => { record(""); OK }
        Ok(Err((code, message))) => { record(&message); code }
        Err(_) => { record("Rust panic in SonicWS native binding"); PANIC }
    }
}

#[unsafe(no_mangle)]
pub extern "C" fn swb_last_error() -> *const c_char {
    LAST_ERROR.with(|slot| slot.borrow().as_ptr())
}
