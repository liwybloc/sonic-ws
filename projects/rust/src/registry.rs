/*
 * Copyright (c) 2026 Lily (liwybloc)
 *
 * Licensed for personal, non-commercial use only. Commercial use, redistribution, sublicensing, sale, rental, lease,
 * or inclusion in a paid product or service is prohibited without prior
 * written permission from the copyright holder.
 *
 * See the LICENSE file in the project root for the full license terms.
 *
 * License-Identifier: LicenseRef-Lily-Personal-NonCommercial-2026
 */

use std::{
    collections::HashMap,
    sync::{Arc, LazyLock},
};

use sonic_ws_core::{
    PacketDef, PacketSchema, PacketType, SchemaLimit, SchemaType, SonicValue,
    codec::{decode::decode_packet, encode::encode_packet, validate::validate_packet},
    enums::{EnumPackage, EnumValue},
};

use crate::{Error, Group, Packet, Quantization, Result, json, packet::Metadata};

/// Ordered packet table used to map tags to one-byte wire keys.
#[derive(Debug, Clone, Default)]
pub struct PacketRegistry {
    packets: Vec<Arc<Packet>>,
    tags: HashMap<String, u8>,
}

impl PacketRegistry {
    pub fn new(packets: impl IntoIterator<Item = Packet>) -> Result<Self> {
        let mut registry = Self::default();
        for packet in packets {
            registry.push(packet)?;
        }
        Ok(registry)
    }

    pub fn push(&mut self, packet: Packet) -> Result<u8> {
        if self.packets.len() >= 255 {
            return Err(Error::Schema(
                "a registry supports at most 255 packets".into(),
            ));
        }
        if self.tags.contains_key(&packet.definition.tag) {
            return Err(Error::Schema(format!(
                "duplicate packet tag \"{}\"",
                packet.definition.tag
            )));
        }
        let key = u8::try_from(self.packets.len() + 1).expect("packet count checked");
        self.tags.insert(packet.definition.tag.clone(), key);
        self.packets.push(Arc::new(packet));
        Ok(key)
    }

    pub fn len(&self) -> usize {
        self.packets.len()
    }
    pub fn is_empty(&self) -> bool {
        self.packets.is_empty()
    }
    pub fn packets(&self) -> impl ExactSizeIterator<Item = &Arc<Packet>> {
        self.packets.iter()
    }
    pub fn key(&self, tag: &str) -> Option<u8> {
        self.tags.get(tag).copied()
    }
    pub fn by_tag(&self, tag: &str) -> Option<&Arc<Packet>> {
        self.key(tag).and_then(|key| self.by_key(key))
    }
    pub fn by_key(&self, key: u8) -> Option<&Arc<Packet>> {
        key.checked_sub(1)
            .and_then(|index| self.packets.get(index as usize))
    }

    pub fn permutation_tag_flags(&self, parent: &str, flags: &[bool]) -> Result<String> {
        let values = self.permutation_values(parent)?;
        if flags.len() != values.len() {
            return Err(Error::Value(format!(
                "variant permutation requires {} boolean flags",
                values.len()
            )));
        }
        let enabled = values
            .iter()
            .zip(flags)
            .filter_map(|(value, enabled)| enabled.then_some(value.as_str()))
            .collect::<std::collections::HashSet<_>>();
        self.find_permutation_tag(parent, &enabled)
    }

    pub fn permutation_tag_map(
        &self,
        parent: &str,
        flags: &HashMap<String, bool>,
    ) -> Result<String> {
        let values = self.permutation_values(parent)?;
        if flags.len() != values.len() || flags.keys().any(|key| !values.contains(key)) {
            return Err(Error::Value(
                "variant permutation map must define every known key".into(),
            ));
        }
        let enabled = values
            .iter()
            .filter_map(|value| flags[value].then_some(value.as_str()))
            .collect::<std::collections::HashSet<_>>();
        self.find_permutation_tag(parent, &enabled)
    }

    fn permutation_values(&self, parent: &str) -> Result<&[String]> {
        self.by_tag(parent)
            .and_then(|packet| packet.group.as_ref())
            .and_then(|group| group.permutation.as_deref())
            .ok_or_else(|| {
                Error::Value(format!(
                    "packet group \"{parent}\" does not define a VariantPermutation"
                ))
            })
    }

    fn find_permutation_tag(
        &self,
        parent: &str,
        enabled: &std::collections::HashSet<&str>,
    ) -> Result<String> {
        if enabled.is_empty() {
            return Ok(parent.to_owned());
        }
        self.packets
            .iter()
            .find_map(|packet| {
                let group = packet.group.as_ref()?;
                if group.parent != parent || group.variant.is_empty() {
                    return None;
                }
                let selected = group
                    .variant
                    .split(',')
                    .collect::<std::collections::HashSet<_>>();
                (selected == *enabled).then(|| packet.definition.tag.clone())
            })
            .ok_or_else(|| Error::Value("permutation contains an opposite combination".into()))
    }

    /// Serializes the table exactly as TypeScript and Python handshake tables do.
    pub fn serialize(&self) -> Result<Vec<u8>> {
        let mut output = Vec::new();
        for packet in &self.packets {
            serialize_packet(packet, &mut output)?;
        }
        Ok(output)
    }

    pub fn deserialize(bytes: &[u8]) -> Result<Self> {
        let mut cursor = Cursor::new(bytes);
        let mut packets = Vec::new();
        while !cursor.is_empty() {
            if packets.len() == 254 {
                return Err(Error::Protocol("too many packets".into()));
            }
            packets.push(deserialize_packet(&mut cursor)?);
        }
        Self::new(packets)
    }
}

static SCHEMA_PACKET: LazyLock<PacketDef> = LazyLock::new(|| {
    use PacketType::*;
    PacketDef {
        tag: "__internal_schema".into(),
        schema: PacketSchema {
            object: true,
            packet_type: SchemaType::Object(vec![
                StringsUtf16,
                Booleans,
                VarInt,
                UBytes,
                UVarInt,
                Reserved16,
                StringsUtf16,
                StringsUtf16,
                Doubles,
                Doubles,
                Doubles,
            ]),
            data_min: SchemaLimit::Object(vec![1, 8, 2, 1, 1, 1, 0, 0, 0, 0, 0]),
            data_max: SchemaLimit::Object(vec![1, 8, 510, 255, 1, u64::MAX, 2_048_383, 1, 1, 1, 1]),
            data_batching: 0,
            max_batch_size: 0,
            dont_spread: false,
            auto_flatten: false,
            gzip_compression: false,
            rereference: false,
        },
        enum_data: Vec::new(),
    }
});

#[derive(serde::Serialize, serde::Deserialize)]
struct SchemaMetadata {
    enums: Vec<Vec<u8>>,
    #[serde(skip_serializing_if = "Option::is_none")]
    group: Option<Group>,
}

fn serialize_packet(packet: &Packet, out: &mut Vec<u8>) -> Result<()> {
    use SonicValue::*;
    let schema = &packet.definition.schema;
    let (types, mins, maxes) = match (&schema.packet_type, &schema.data_min, &schema.data_max) {
        (SchemaType::Single(kind), SchemaLimit::Single(min), SchemaLimit::Single(max)) => (
            std::slice::from_ref(kind),
            std::slice::from_ref(min),
            std::slice::from_ref(max),
        ),
        (SchemaType::Object(types), SchemaLimit::Object(mins), SchemaLimit::Object(maxes))
            if !types.is_empty()
                && types.len() <= 255
                && types.len() == mins.len()
                && types.len() == maxes.len() =>
        {
            (types.as_slice(), mins.as_slice(), maxes.as_slice())
        }
        _ => {
            return Err(Error::Schema(
                "schema type and range shapes do not match".into(),
            ));
        }
    };
    let flags = [
        schema.dont_spread,
        packet.asynchronous,
        schema.object,
        schema.auto_flatten,
        schema.gzip_compression,
        schema.rereference,
        packet.replay,
        packet
            .quantized
            .is_some_and(|settings| settings.track_error),
    ];
    let enums = packet
        .definition
        .enum_data
        .iter()
        .map(|package| {
            let mut bytes = Vec::new();
            serialize_enum(package, &mut bytes)?;
            Ok(bytes)
        })
        .collect::<Result<_>>()?;
    let metadata = serde_json::to_value(SchemaMetadata {
        enums,
        group: packet.group.clone(),
    })?;
    let batching = u32::try_from(schema.data_batching)
        .map_err(|_| Error::Schema("negative batching interval".into()))?;
    let ranges = mins
        .iter()
        .chain(maxes)
        .map(|&value| {
            i32::try_from(value)
                .map(|value| I64(i64::from(value)))
                .map_err(|_| Error::Schema("packet range exceeds signed 32 bits".into()))
        })
        .collect::<Result<_>>()?;
    let payload = encode_packet(
        &SCHEMA_PACKET,
        &Array(vec![
            Array(vec![String(packet.definition.tag.clone())]),
            Array(flags.into_iter().map(Bool).collect()),
            Array(ranges),
            Array(types.iter().map(|kind| U64(*kind as u64)).collect()),
            Array(vec![U64(u64::from(batching))]),
            Bytes(json::encode(&serde_json::Value::Array(vec![metadata]))?),
            Array(
                packet
                    .fields
                    .iter()
                    .flatten()
                    .cloned()
                    .map(String)
                    .collect(),
            ),
            Array(packet.constructor.iter().cloned().map(String).collect()),
            Array(packet.value_range.min.into_iter().map(F64).collect()),
            Array(packet.value_range.max.into_iter().map(F64).collect()),
            Array(
                packet
                    .quantized
                    .into_iter()
                    .map(|settings| F64(settings.scale))
                    .collect(),
            ),
        ]),
    )?;
    write_varint(payload.len() as u64, out);
    out.extend(payload);
    Ok(())
}

fn deserialize_packet(cursor: &mut Cursor<'_>) -> Result<Packet> {
    use SonicValue::*;
    let invalid = || Error::Protocol("invalid packet definition".into());
    let length = cursor.varint_usize()?;
    let payload = cursor.take(length)?;
    validate_packet(&SCHEMA_PACKET, payload)?;
    let Array(fields) = decode_packet(&SCHEMA_PACKET, payload)? else {
        return Err(invalid());
    };
    let [
        Array(tags),
        Array(flags),
        Array(ranges),
        Array(kinds),
        Array(batches),
        Bytes(metadata),
        Array(names),
        Array(constructors),
        Array(mins),
        Array(maxes),
        Array(scales),
    ]: [_; 11] = fields.try_into().map_err(|_| invalid())?
    else {
        return Err(invalid());
    };
    let [String(tag)] = tags.as_slice() else {
        return Err(invalid());
    };
    let [
        Bool(dont_spread),
        Bool(asynchronous),
        Bool(object),
        Bool(auto_flatten),
        Bool(gzip_compression),
        Bool(rereference),
        Bool(replay),
        Bool(track_error),
    ] = flags.as_slice()
    else {
        return Err(invalid());
    };
    let [U64(batch)] = batches.as_slice() else {
        return Err(invalid());
    };
    let batching = i32::try_from(*batch).map_err(|_| invalid())?;
    let [metadata]: [SchemaMetadata; 1] = serde_json::from_value(json::decode(&metadata)?)?;
    let enum_data = metadata
        .enums
        .iter()
        .map(|bytes| {
            let mut cursor = Cursor::new(bytes);
            let package = deserialize_enum(&mut cursor)?;
            if !cursor.is_empty() {
                return Err(invalid());
            }
            Ok(package)
        })
        .collect::<Result<Vec<_>>>()?;
    let types = kinds
        .iter()
        .map(|value| match value {
            U64(kind) => packet_type(u8::try_from(*kind).map_err(|_| invalid())?),
            _ => Err(invalid()),
        })
        .collect::<Result<Vec<_>>>()?;
    let count = types.len();
    if count == 0
        || ranges.len() != count * 2
        || (!object && count != 1)
        || types
            .iter()
            .filter(|&&kind| kind == PacketType::Enums)
            .count()
            != enum_data.len()
    {
        return Err(invalid());
    }
    let ranges = ranges
        .iter()
        .map(|value| match value {
            I64(value) if (0..=2_048_383).contains(value) => Ok(*value as u64),
            _ => Err(invalid()),
        })
        .collect::<Result<Vec<_>>>()?;
    let (data_mins, data_maxes) = ranges.split_at(count);
    if data_mins.iter().zip(data_maxes).any(|(min, max)| min > max) {
        return Err(invalid());
    }
    let (packet_type, data_min, data_max) = if *object {
        (
            SchemaType::Object(types),
            SchemaLimit::Object(data_mins.to_vec()),
            SchemaLimit::Object(data_maxes.to_vec()),
        )
    } else {
        (
            SchemaType::Single(types[0]),
            SchemaLimit::Single(data_mins[0]),
            SchemaLimit::Single(data_maxes[0]),
        )
    };
    let names = names
        .into_iter()
        .map(|value| match value {
            String(value) => Ok(value),
            _ => Err(invalid()),
        })
        .collect::<Result<Vec<_>>>()?;
    let constructor = match constructors.as_slice() {
        [] => None,
        [String(value)] => Some(value.clone()),
        _ => return Err(invalid()),
    };
    let optional_number = |values: &[SonicValue]| match values {
        [] => Ok(None),
        [F64(value)] if value.is_finite() => Ok(Some(*value)),
        _ => Err(invalid()),
    };
    let scale = optional_number(&scales)?;
    if scale.is_some_and(|value| value <= 0.0) {
        return Err(invalid());
    }
    let mut packet = Packet::from_parts(
        PacketDef {
            tag: tag.clone(),
            schema: PacketSchema {
                object: *object,
                packet_type,
                data_min,
                data_max,
                data_batching: batching,
                max_batch_size: 10,
                dont_spread: *dont_spread,
                auto_flatten: *auto_flatten,
                gzip_compression: *gzip_compression,
                rereference: *rereference,
            },
            enum_data,
        },
        Metadata {
            schema: (!names.is_empty()).then_some(names),
            quantized: scale.map(|scale| Quantization {
                scale,
                track_error: *track_error,
            }),
            min: optional_number(&mins)?,
            max: optional_number(&maxes)?,
            group: metadata.group,
            constructor,
            replay: *replay,
        },
    );
    packet.asynchronous = *asynchronous;
    Ok(packet)
}

fn serialize_enum(package: &EnumPackage, out: &mut Vec<u8>) -> Result<()> {
    write_latin1(&package.name, out)?;
    out.push(
        u8::try_from(package.values.len())
            .map_err(|_| Error::Schema("enum supports at most 255 values".into()))?,
    );
    for value in &package.values {
        let (kind, text) = match value {
            EnumValue::String(value) => (0, value.clone()),
            EnumValue::Number(value) => (1, value.to_string()),
            EnumValue::Bool(value) => (2, value.to_string()),
            EnumValue::Undefined => (3, "undefined".into()),
            EnumValue::Null => (4, "null".into()),
        };
        write_latin1(&text, out)?;
        let length_index = out.len() - text.len() - 1;
        out.insert(length_index + 1, kind);
    }
    Ok(())
}

fn deserialize_enum(cursor: &mut Cursor<'_>) -> Result<EnumPackage> {
    let name = cursor.read_latin1()?;
    let count = cursor.u8()?;
    let mut values = Vec::with_capacity(count as usize);
    for _ in 0..count {
        let length = cursor.u8()? as usize;
        let kind = cursor.u8()?;
        let text = latin1(cursor.take(length)?);
        values.push(match kind {
            0 => EnumValue::String(text),
            1 => EnumValue::Number(
                text.parse()
                    .map_err(|_| Error::Protocol("invalid enum number".into()))?,
            ),
            2 => EnumValue::Bool(text == "true"),
            3 => EnumValue::Undefined,
            4 => EnumValue::Null,
            _ => return Err(Error::Protocol("invalid enum value type".into())),
        });
    }
    Ok(EnumPackage { name, values })
}

fn write_latin1(value: &str, out: &mut Vec<u8>) -> Result<()> {
    let bytes = value
        .chars()
        .map(|character| {
            u8::try_from(u32::from(character))
                .map_err(|_| Error::Schema("schema text must be Latin-1".into()))
        })
        .collect::<Result<Vec<_>>>()?;
    out.push(
        u8::try_from(bytes.len())
            .map_err(|_| Error::Schema("schema text exceeds 255 bytes".into()))?,
    );
    out.extend(bytes);
    Ok(())
}

fn latin1(bytes: &[u8]) -> String {
    bytes.iter().map(|byte| char::from(*byte)).collect()
}
fn write_varint(mut value: u64, output: &mut Vec<u8>) {
    loop {
        let mut byte = (value & 0x7f) as u8;
        value >>= 7;
        if value != 0 {
            byte |= 0x80;
        }
        output.push(byte);
        if value == 0 {
            break;
        }
    }
}
fn packet_type(value: u8) -> Result<PacketType> {
    Ok(match value {
        0 => PacketType::None,
        1 => PacketType::Raw,
        2 => PacketType::StringsAscii,
        3 => PacketType::StringsUtf16,
        4 => PacketType::Enums,
        5 => PacketType::Bytes,
        6 => PacketType::UBytes,
        7 => PacketType::Shorts,
        8 => PacketType::UShorts,
        9 => PacketType::VarInt,
        10 => PacketType::UVarInt,
        11 => PacketType::Deltas,
        12 => PacketType::Floats,
        13 => PacketType::Doubles,
        14 => PacketType::Booleans,
        16 => PacketType::Reserved16,
        17 => PacketType::Hex,
        _ => return Err(Error::Protocol(format!("unknown packet type {value}"))),
    })
}

struct Cursor<'a> {
    bytes: &'a [u8],
    offset: usize,
}
impl<'a> Cursor<'a> {
    fn new(bytes: &'a [u8]) -> Self {
        Self { bytes, offset: 0 }
    }
    fn is_empty(&self) -> bool {
        self.offset == self.bytes.len()
    }
    fn take(&mut self, length: usize) -> Result<&'a [u8]> {
        let end = self
            .offset
            .checked_add(length)
            .ok_or_else(|| Error::Protocol("frame length overflow".into()))?;
        if end > self.bytes.len() {
            return Err(Error::Protocol("truncated schema table".into()));
        }
        let value = &self.bytes[self.offset..end];
        self.offset = end;
        Ok(value)
    }
    fn u8(&mut self) -> Result<u8> {
        Ok(self.take(1)?[0])
    }
    fn varint(&mut self) -> Result<u64> {
        let mut value = 0_u64;
        for shift in (0..=63).step_by(7) {
            let byte = self.u8()?;
            value |= u64::from(byte & 0x7f) << shift;
            if byte & 0x80 == 0 {
                return Ok(value);
            }
        }
        Err(Error::Protocol("variable integer is too long".into()))
    }
    fn varint_usize(&mut self) -> Result<usize> {
        usize::try_from(self.varint()?)
            .map_err(|_| Error::Protocol("length exceeds this platform".into()))
    }
    fn read_latin1(&mut self) -> Result<String> {
        let length = self.u8()? as usize;
        Ok(latin1(self.take(length)?))
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::Packet;
    use sonic_ws_core::PacketType;

    #[test]
    fn registry_roundtrips_negotiated_metadata() {
        let packet = Packet::builder("movement.move", PacketType::VarInt)
            .data_range(3, 3)
            .schema(["dx", "dy", "dz"])
            .quantized(1000.0)
            .value_range(Some(-10.0), Some(10.0))
            .replay(true)
            .build()
            .unwrap();
        let registry = PacketRegistry::new([packet]).unwrap();
        let decoded = PacketRegistry::deserialize(&registry.serialize().unwrap()).unwrap();
        let packet = decoded.by_tag("movement.move").unwrap();
        assert_eq!(
            packet.fields.as_deref(),
            Some(["dx".into(), "dy".into(), "dz".into()].as_slice())
        );
        assert_eq!(packet.quantized.unwrap().scale, 1000.0);
        assert!(packet.replay);
    }

    #[test]
    fn registry_rejects_duplicate_tags_and_invalid_wire_types() {
        let first = Packet::builder("same", PacketType::None).build().unwrap();
        let second = Packet::builder("same", PacketType::None).build().unwrap();
        assert!(PacketRegistry::new([first, second]).is_err());
        assert!(PacketRegistry::deserialize(&[1, b'x', 0, 2, b'{', b'}', 0, 0, 0, 0, 15]).is_err());
    }
}
