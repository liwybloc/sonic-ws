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

use sonic_ws_core::{PacketDef, PacketSchema, PacketType, SchemaType, SchemaLimit, SonicValue,
    batching, compression::gzip, enums::{EnumPackage, EnumValue},
    codec::{encode::encode_packet, decode::decode_packet, validate::validate_packet}};
use crate::{error::{guard, invalid, codec, Result},
    memory::{Buffer, get, owned, release, slice, text}, value::Value};

pub struct Schema(PacketDef);

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Field {
    pub(crate) kind: u8,
    pub(crate) min: u64,
    pub(crate) max: u64,
    // For enum fields only: an array of SonicValue primitives.
    pub(crate) enum_values: *const Value,
}

fn kind(n: u8) -> Result<PacketType> {
    use PacketType::*;
    Ok(match n {
        0 => None, 1 => Raw, 2 => StringsAscii, 3 => StringsUtf16,
        4 => Enums, 5 => Bytes, 6 => UBytes, 7 => Shorts, 8 => UShorts,
        9 => VarInt, 10 => UVarInt, 11 => Deltas, 12 => Floats,
        13 => Doubles, 14 => Booleans, 16 => Reserved16, 17 => Hex,
        _ => return Err(invalid("unknown packet type")),
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_schema_create(tag: *const u8, tag_len: usize,
    fields: *const Field, count: usize, object: u8, compressed: u8,
    out: *mut *mut Schema) -> i32 {
    guard(|| unsafe {
        if object > 1 || compressed > 1 || count == 0 || count > 1024 ||
            (object == 0 && count != 1) || (object != 0 && compressed != 0) {
            return Err(invalid("invalid schema shape or compression flags"));
        }
        let mut types = Vec::with_capacity(count);
        let mut mins = Vec::with_capacity(count);
        let mut maxes = Vec::with_capacity(count);
        let mut enum_data = Vec::new();
        for (i, field) in slice(fields, count)?.iter().enumerate() {
            let ty = kind(field.kind)?;
            if field.min > field.max { return Err(invalid("minimum exceeds maximum")); }
            if ty == PacketType::Enums {
                let SonicValue::Array(items) = &get(field.enum_values)?.0 else {
                    return Err(invalid("enum values must be an array"));
                };
                if items.is_empty() || items.len() > 256 {
                    return Err(invalid("enum requires 1 to 256 values"));
                }
                let mut values = Vec::with_capacity(items.len());
                for item in items {
                    let v = EnumValue::from_sonic(item).map_err(codec)?;
                    if values.contains(&v) { return Err(invalid("duplicate enum value")); }
                    values.push(v);
                }
                enum_data.push(EnumPackage { name: format!("field-{i}"), values });
            } else if !field.enum_values.is_null() {
                return Err(invalid("enum table supplied for non-enum field"));
            }
            types.push(ty); mins.push(field.min); maxes.push(field.max);
        }
        let (packet_type, data_min, data_max) = if object == 0 {
            (SchemaType::Single(types[0]), SchemaLimit::Single(mins[0]), SchemaLimit::Single(maxes[0]))
        } else {
            (SchemaType::Object(types), SchemaLimit::Object(mins), SchemaLimit::Object(maxes))
        };
        owned(out, Schema(PacketDef { tag: text(tag, tag_len)?.to_owned(), enum_data,
            schema: PacketSchema { object: object != 0, packet_type, data_min, data_max,
                data_batching: 0, max_batch_size: 0, dont_spread: false,
                auto_flatten: false, rereference: false, gzip_compression: compressed != 0 } }))
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_schema_free(p: *mut Schema) {
    let _ = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| unsafe { release(p) }));
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_encode(p: *const Schema, value: *const Value, out: *mut *mut Buffer) -> i32 {
    guard(|| unsafe {
        let p = &get(p)?.0;
        let bytes = encode_packet(p, &get(value)?.0).map_err(codec)?;
        validate_packet(p, &bytes).map_err(codec)?;
        owned(out, Buffer(bytes))
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_validate(p: *const Schema, data: *const u8, len: usize) -> i32 {
    guard(|| unsafe { validate_packet(&get(p)?.0, slice(data, len)?).map_err(codec) })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_decode(p: *const Schema, data: *const u8, len: usize, out: *mut *mut Value) -> i32 {
    guard(|| unsafe {
        let p = &get(p)?.0;
        let bytes = slice(data, len)?;
        validate_packet(p, bytes).map_err(codec)?;
        owned(out, Value(decode_packet(p, bytes).map_err(codec)?))
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_deflate(data: *const u8, len: usize, out: *mut *mut Buffer) -> i32 {
    guard(|| unsafe { owned(out, Buffer(gzip::compress(slice(data, len)?).map_err(codec)?)) })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_inflate(data: *const u8, len: usize, limit: usize, out: *mut *mut Buffer) -> i32 {
    guard(|| unsafe { owned(out, Buffer(gzip::decompress_limited(slice(data, len)?, limit.min(gzip::MAX_DECOMPRESSED_SIZE)).map_err(codec)?)) })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_batch_encode(values: *const Value, compressed: u8, out: *mut *mut Buffer) -> i32 {
    guard(|| unsafe {
        if compressed > 1 { return Err(invalid("invalid compression flag")); }
        let SonicValue::Array(items) = &get(values)?.0 else { return Err(invalid("expected array of bytes")); };
        let parts = items.iter().map(|v| match v {
            SonicValue::Bytes(b) => Ok(b.clone()), _ => Err(invalid("expected bytes in batch")),
        }).collect::<Result<Vec<_>>>()?;
        let bytes = batching::encode_batches(&parts).map_err(codec)?;
        let bytes = if compressed != 0 { gzip::compress(&bytes).map_err(codec)? } else { bytes };
        owned(out, Buffer(bytes))
    })
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn swb_batch_decode(data: *const u8, len: usize, compressed: u8,
    max_parts: usize, max_bytes: usize, out: *mut *mut Value) -> i32 {
    guard(|| unsafe {
        if compressed > 1 { return Err(invalid("invalid compression flag")); }
        let bytes = slice(data, len)?;
        if max_parts == 0 || max_parts > 1_000_000 { return Err(invalid("batch part limit must be 1 to 1000000")); }
        let limit = max_bytes.min(gzip::MAX_DECOMPRESSED_SIZE);
        let inflated;
        let bytes = if compressed != 0 {
            inflated = gzip::decompress_limited(bytes, limit).map_err(codec)?;
            inflated.as_slice()
        } else {
            if len > limit { return Err(invalid("batch exceeds byte limit")); }
            bytes
        };
        let parts = batching::decode_batches_limited(bytes, max_parts).map_err(codec)?;
        owned(out, Value(SonicValue::Array(parts.into_iter().map(SonicValue::Bytes).collect())))
    })
}
