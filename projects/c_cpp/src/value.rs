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

use sonic_ws_core::SonicValue;
use crate::{error::{guard, invalid, wrong_type}, memory::{get, get_mut, owned, release, slice, text, write}};

pub struct Value(pub(crate) SonicValue);

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_value_free(p: *mut Value) {
    let _ = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| unsafe { release(p) }));
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_value_clone(p: *const Value, out: *mut *mut Value) -> i32 {
    guard(|| unsafe { owned(out, Value(get(p)?.0.clone())) })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_value_kind(p: *const Value, out: *mut u32) -> i32 {
    guard(|| unsafe {
        let kind = match &get(p)?.0 {
            SonicValue::Null => 0, SonicValue::Undefined => 1, SonicValue::Bool(_) => 2,
            SonicValue::I64(_) => 3, SonicValue::U64(_) => 4, SonicValue::F32(_) => 5,
            SonicValue::F64(_) => 6, SonicValue::String(_) => 7, SonicValue::Bytes(_) => 8,
            SonicValue::Array(_) => 9, SonicValue::Object(_) => 10,
        };
        write(out, kind)
    })
}

macro_rules! scalar {
    ($new:ident, $read:ident, $ty:ty, $variant:ident) => {
        #[unsafe(no_mangle)]
        pub unsafe extern "C" fn $new(n: $ty, out: *mut *mut Value) -> i32 {
            guard(|| unsafe { owned(out, Value(SonicValue::$variant(n))) })
        }
        #[unsafe(no_mangle)]
        pub unsafe extern "C" fn $read(p: *const Value, out: *mut $ty) -> i32 {
            guard(|| unsafe {
                match &get(p)?.0 {
                    SonicValue::$variant(n) => write(out, *n),
                    _ => Err(wrong_type("incorrect scalar value type")),
                }
            })
        }
    };
}
scalar!(swb_value_i64, swb_value_get_i64, i64, I64);
scalar!(swb_value_u64, swb_value_get_u64, u64, U64);
scalar!(swb_value_f32, swb_value_get_f32, f32, F32);
scalar!(swb_value_f64, swb_value_get_f64, f64, F64);

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_value_bool(n: u8, out: *mut *mut Value) -> i32 {
    guard(|| unsafe {
        if n > 1 { return Err(invalid("boolean must be 0 or 1")); }
        owned(out, Value(SonicValue::Bool(n != 0)))
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_value_get_bool(p: *const Value, out: *mut u8) -> i32 {
    guard(|| unsafe {
        match &get(p)?.0 {
            SonicValue::Bool(n) => write(out, u8::from(*n)),
            _ => Err(wrong_type("expected boolean")),
        }
    })
}

macro_rules! empty {
    ($new:ident, $value:expr) => {
        #[unsafe(no_mangle)]
        pub unsafe extern "C" fn $new(out: *mut *mut Value) -> i32 {
            guard(|| unsafe { owned(out, Value($value)) })
        }
    };
}
empty!(swb_value_null, SonicValue::Null);
empty!(swb_value_undefined, SonicValue::Undefined);
empty!(swb_value_array, SonicValue::Array(Vec::new()));
empty!(swb_value_object, SonicValue::Object(Vec::new()));

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_value_string(p: *const u8, len: usize, out: *mut *mut Value) -> i32 {
    guard(|| unsafe { owned(out, Value(SonicValue::String(text(p, len)?.to_owned()))) })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_value_bytes(p: *const u8, len: usize, out: *mut *mut Value) -> i32 {
    guard(|| unsafe { owned(out, Value(SonicValue::Bytes(slice(p, len)?.to_vec()))) })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_value_view(p: *const Value, data: *mut *const u8, len: *mut usize) -> i32 {
    guard(|| unsafe {
        if data.is_null() || len.is_null() { return Err(invalid("null view output")); }
        let bytes = match &get(p)?.0 {
            SonicValue::String(s) => s.as_bytes(), SonicValue::Bytes(b) => b.as_slice(),
            _ => return Err(wrong_type("expected string or bytes")),
        };
        write(data, bytes.as_ptr())?;
        write(len, bytes.len())
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_value_len(p: *const Value, out: *mut usize) -> i32 {
    guard(|| unsafe {
        let len = match &get(p)?.0 {
            SonicValue::Array(a) => a.len(), SonicValue::Object(o) => o.len(),
            _ => return Err(wrong_type("expected array or object")),
        };
        write(out, len)
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_array_push(p: *mut Value, item: *const Value) -> i32 {
    guard(|| unsafe {
        let item = get(item)?.0.clone();
        match &mut get_mut(p)?.0 {
            SonicValue::Array(a) => { a.push(item); Ok(()) }
            _ => Err(wrong_type("expected array")),
        }
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_array_get(p: *const Value, index: usize, out: *mut *mut Value) -> i32 {
    guard(|| unsafe {
        match &get(p)?.0 {
            SonicValue::Array(a) => owned(out, Value(a.get(index).ok_or_else(|| invalid("array index out of bounds"))?.clone())),
            _ => Err(wrong_type("expected array")),
        }
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_object_set(p: *mut Value, key: *const u8, len: usize, item: *const Value) -> i32 {
    guard(|| unsafe {
        let key = text(key, len)?.to_owned();
        let item = get(item)?.0.clone();
        match &mut get_mut(p)?.0 {
            SonicValue::Object(o) => {
                if let Some((_, v)) = o.iter_mut().find(|(k, _)| k.as_str() == key.as_str()) { *v = item; }
                else { o.push((key, item)); }
                Ok(())
            }
            _ => Err(wrong_type("expected object")),
        }
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_object_get(p: *const Value, key: *const u8, len: usize, out: *mut *mut Value) -> i32 {
    guard(|| unsafe {
        let key = text(key, len)?;
        match &get(p)?.0 {
            SonicValue::Object(o) => owned(out, Value(o.iter().find(|(k, _)| k.as_str() == key).ok_or_else(|| invalid("object key not found"))?.1.clone())),
            _ => Err(wrong_type("expected object")),
        }
    })
}
#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_object_key(p: *const Value, index: usize, out: *mut *mut Value) -> i32 {
    guard(|| unsafe {
        match &get(p)?.0 {
            SonicValue::Object(o) => owned(out, Value(SonicValue::String(o.get(index).ok_or_else(|| invalid("object index out of bounds"))?.0.clone()))),
            _ => Err(wrong_type("expected object")),
        }
    })
}

// Bulk numeric marshalling: one handle allocation instead of one per element.
macro_rules! numeric_array {
    ($make:ident, $copy:ident, $ty:ty, $variant:ident) => {
        #[unsafe(no_mangle)]
        pub unsafe extern "C" fn $make(data: *const $ty, len: usize, out: *mut *mut Value) -> i32 {
            guard(|| unsafe {
                let values = slice(data, len)?.iter().copied().map(SonicValue::$variant).collect();
                owned(out, Value(SonicValue::Array(values)))
            })
        }
        #[unsafe(no_mangle)]
        pub unsafe extern "C" fn $copy(p: *const Value, out: *mut $ty, capacity: usize) -> i32 {
            guard(|| unsafe {
                let SonicValue::Array(values) = &get(p)?.0 else { return Err(wrong_type("expected array")); };
                if values.len() > capacity || (!values.is_empty() && out.is_null()) { return Err(invalid("insufficient output capacity")); }
                if !values.iter().all(|v| matches!(v, SonicValue::$variant(_))) { return Err(wrong_type("incorrect array element type")); }
                for (i, value) in values.iter().enumerate() {
                    if let SonicValue::$variant(n) = value { out.add(i).write(*n); }
                }
                Ok(())
            })
        }
    };
}
numeric_array!(swb_array_i64, swb_array_copy_i64, i64, I64);
numeric_array!(swb_array_u64, swb_array_copy_u64, u64, U64);
numeric_array!(swb_array_f32, swb_array_copy_f32, f32, F32);
numeric_array!(swb_array_f64, swb_array_copy_f64, f64, F64);
