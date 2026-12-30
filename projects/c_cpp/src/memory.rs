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

use crate::error::{Result, guard, invalid};

// These helpers require valid, appropriately aligned foreign memory for the
// duration of the call. Null checks cannot detect dangling or forged pointers.
pub(crate) unsafe fn get<'a, T>(p: *const T) -> Result<&'a T> {
    unsafe { p.as_ref() }.ok_or_else(|| invalid("null input handle"))
}

pub(crate) unsafe fn get_mut<'a, T>(p: *mut T) -> Result<&'a mut T> {
    unsafe { p.as_mut() }.ok_or_else(|| invalid("null input handle"))
}

pub(crate) unsafe fn slice<'a, T>(p: *const T, len: usize) -> Result<&'a [T]> {
    if len == 0 { return Ok(&[]); }
    if p.is_null() || len > isize::MAX as usize / std::mem::size_of::<T>().max(1) {
        return Err(invalid("invalid input slice"));
    }
    Ok(unsafe { std::slice::from_raw_parts(p, len) })
}

pub(crate) unsafe fn text<'a>(p: *const u8, len: usize) -> Result<&'a str> {
    std::str::from_utf8(unsafe { slice(p, len)? }).map_err(|_| invalid("invalid UTF-8"))
}

pub(crate) unsafe fn write<T>(out: *mut T, value: T) -> Result<()> {
    if out.is_null() { return Err(invalid("null output pointer")); }
    unsafe { out.write(value); }
    Ok(())
}

pub(crate) unsafe fn owned<T>(out: *mut *mut T, value: T) -> Result<()> {
    if out.is_null() { return Err(invalid("null output pointer")); }
    unsafe { out.write(Box::into_raw(Box::new(value))); }
    Ok(())
}

pub(crate) unsafe fn release<T>(p: *mut T) {
    if !p.is_null() { drop(unsafe { Box::from_raw(p) }); }
}

pub struct Buffer(pub(crate) Vec<u8>);

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_buffer_free(p: *mut Buffer) {
    let _ = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| unsafe { release(p) }));
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_buffer_view(p: *const Buffer, data: *mut *const u8, len: *mut usize) -> i32 {
    guard(|| unsafe {
        if data.is_null() || len.is_null() { return Err(invalid("null view output")); }
        let bytes = &get(p)?.0;
        write(data, bytes.as_ptr())?;
        write(len, bytes.len())
    })
}
