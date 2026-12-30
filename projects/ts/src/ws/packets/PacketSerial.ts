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

import { DefineEnum } from "../util/enums/EnumHandler";
import { EnumPackage, TYPE_CONVERSION_MAP } from "../util/enums/EnumType";
import { convertVarInt, readVarInt } from "../util/packets/CompressionUtil";
import { ArguableType, CreateObjPacket } from "../util/packets/PacketUtils";
import { as8String } from "../util/StringUtil";
import { Packet } from "./Packets";
import { PacketSchema } from "./PacketSchema";
import { PacketType } from "./PacketType";

type PacketMetadata = {
    enums: number[][];
    group?: {
        parent: string;
        variant: string;
        isParent: boolean;
        permutation?: readonly string[];
    };
};

export class PacketSerial {

    private static toArr<T extends number>(val: T): [T];
    private static toArr<T extends readonly number[]>(val: T): T;
    private static toArr(val: number | readonly number[]): readonly number[];
    private static toArr(val: number | readonly number[]): readonly number[] {
        return typeof val === "number" ? [val] : val;
    }

    private static _codec: ReturnType<typeof CreateObjPacket>;

    private static codec() {
        return this._codec ??= CreateObjPacket({
            tag: "__internal_schema",
            types: [
                PacketType.STRINGS_UTF16,
                PacketType.BOOLEANS,
                PacketType.VARINT,
                PacketType.UBYTES,
                PacketType.UVARINT,
                PacketType.JSON,
                PacketType.STRINGS_UTF16,
                PacketType.STRINGS_UTF16,
                PacketType.DOUBLES,
                PacketType.DOUBLES,
                PacketType.DOUBLES,
            ],
            dataMins: [1, 8, 2, 1, 1, 1, 0, 0, 0, 0, 0],
            dataMaxes: [1, 8, 510, 255, 1, 1, 2048383, 1, 1, 1, 1],
            gzipCompression: false,
        });
    }

    private static decodeEnums(serialized: number[][]): EnumPackage[] {
        return serialized.map(bytes => {
            const data = Uint8Array.from(bytes);
            let offset = 0;
            const tagLength = data[offset++];
            const tag = as8String(data.slice(offset, offset += tagLength));
            const valueCount = data[offset++];
            const values: unknown[] = [];

            for (let index = 0; index < valueCount; index++) {
                const valueLength = data[offset++];
                const valueType = data[offset++];
                const value = as8String(data.slice(offset, offset += valueLength));
                values.push(TYPE_CONVERSION_MAP[valueType](value));
            }

            if (offset !== data.length) throw new Error(`Invalid serialized enum: ${tag}`);
            return DefineEnum(tag, values);
        });
    }

    public static serialize<
        T extends PacketType | readonly PacketType[],
        S extends PacketSchema<T>,
        A extends boolean,
    >(packet: Packet<T, S, A>): number[] {
        const flags = [
            packet.dontSpread,
            packet.async,
            packet.object,
            packet.autoFlatten,
            packet.gzipCompression,
            packet.rereference,
            packet.replay,
            packet.quantized?.trackError === true,
        ];

        const metadata: PacketMetadata = {
            enums: packet.enumData.map(value => value.serialize()),
            group: packet.parent === undefined ? undefined : {
                parent: packet.parent,
                variant: packet.variant ?? "",
                isParent: packet.isParent,
                permutation: packet.permutationValues,
            },
        };

        const mins = this.toArr(packet.dataMin);
        const maxes = this.toArr(packet.dataMax);
        const types = this.toArr(packet.type);

        const encoded = this.codec().processSend([
            [packet.tag],
            flags,
            [...mins, ...maxes],
            types,
            [packet.dataBatching],
            [metadata],
            packet.fields ?? [],
            packet.constructorName === undefined ? [] : [packet.constructorName],
            packet.valueMin === undefined ? [] : [packet.valueMin],
            packet.valueMax === undefined ? [] : [packet.valueMax],
            packet.quantized === undefined ? [] : [packet.quantized.scale],
        ]);

        return [...convertVarInt(encoded.length), ...encoded];
    }

    public static deserialize(
        data: Uint8Array,
        offset: number,
        client: boolean,
    ): [packet: Packet<any, any>, offset: number] {
        const beginningOffset = offset;
        const [payloadOffset, payloadLength] = readVarInt(data, offset);
        offset = payloadOffset;

        if (!Number.isSafeInteger(payloadLength) || payloadLength < 0 || payloadLength > data.length - offset) {
            throw new Error("Invalid packet definition length");
        }

        const payload = data.subarray(offset, offset + payloadLength);
        offset += payloadLength;

        const [
            [tag],
            flags,
            ranges,
            types,
            [dataBatching],
            [metadata],
            fields,
            constructorNames,
            valueMins,
            valueMaxes,
            scales,
        ] = this.codec().processReceive(payload, null);

        if (flags.length !== 8) {
            throw new Error(`Invalid packet flags: ${tag}`);
        }

        const [
            dontSpread,
            async,
            isObject,
            autoFlatten,
            gzipCompression,
            rereference,
            replay,
            trackError,
        ] = flags;

        const mins = ranges.slice(0, types.length);
        const maxes = ranges.slice(types.length);

        if (ranges.length !== types.length * 2 || types.length === 0 || types.length > 255) {
            throw new Error(`Invalid packet shape: ${tag}`);
        }

        if (!isObject && types.length !== 1) {
            throw new Error(`Invalid scalar packet definition: ${tag}`);
        }

        if (
            constructorNames.length > 1 ||
            valueMins.length > 1 ||
            valueMaxes.length > 1 ||
            scales.length > 1
        ) {
            throw new Error(`Invalid optional packet metadata: ${tag}`);
        }

        const quantized = scales.length ? {
            scale: scales[0],
            trackError,
        } : undefined;

        const enums = this.decodeEnums(metadata.enums);
        let enumIndex = 0;

        const restoreType = (type: PacketType): ArguableType => {
            if (type !== PacketType.ENUMS) return type;

            const result = enums[enumIndex++];
            if (!result) throw new Error(`Missing enum definition for packet: ${tag}`);
            return result;
        };

        const restoredTypes = types.map(restoreType);

        const schema = new PacketSchema<any>(
            isObject,
            isObject ? restoredTypes : restoredTypes[0],
            async,
            isObject ? mins : mins[0],
            isObject ? maxes : maxes[0],
            -1,
            dontSpread,
            autoFlatten,
            rereference,
            dataBatching,
            -1,
            gzipCompression,
            fields.length ? fields : undefined,
            quantized,
            valueMins[0],
            valueMaxes[0],
            metadata.group,
            constructorNames[0],
            replay,
        );

        return [new Packet(tag, schema, null, false, client), offset - beginningOffset];
    }

    public static deserializeAll(data: Uint8Array, client: boolean): Packet<any, any>[] {
        const packets: Packet<any, any>[] = [];

        let offset = 0;
        while (offset < data.length) {
            const [packet, length] = this.deserialize(data, offset, client);
            packets.push(packet);
            offset += length;
        }

        return packets;
    }
}