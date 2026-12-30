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

import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { CreatePacket, PacketType } from "../dist/index.js";
import { PacketSerial } from "../dist/ws/packets/PacketSerial.js";

const corpus = JSON.parse(await readFile(new URL("../../../protocol/golden-vectors.json", import.meta.url)));
assert.equal(corpus.protocolVersion, 26);

const ping = CreatePacket({ tag: "ping", type: PacketType.UBYTES, dataMin: 1, dataMax: 1 });
assert.equal(Buffer.from(PacketSerial.serialize(ping)).toString("hex"), corpus.pingSchemaHex);

for (const vector of corpus.vectors) {
    const count = vector.type === "HEX" ? vector.values[0].length / 2 : Array.isArray(vector.values) ? vector.values.length : vector.schema?.length ?? 1;
    const packet = CreatePacket({
        tag: vector.name,
        type: PacketType[vector.type],
        schema: vector.schema,
        autoFlatten: vector.autoFlatten,
        quantized: vector.quantized,
        dataMin: vector.autoFlatten ? undefined : vector.type === "HEX" ? 1 : count,
        dataMax: vector.autoFlatten ? undefined : vector.type === "HEX" ? count : count,
    });
    const input = vector.schema ? [vector.values] : vector.values;
    const prepared = packet.prepareSend(input, 0);
    const encoded = prepared.length ? await packet.processSend(prepared) : new Uint8Array();
    assert.equal(Buffer.from(encoded).toString("hex"), vector.hex, `${vector.name} encoded bytes`);
    const decoded = await packet.listen(encoded, null);
    assert.notEqual(typeof decoded, "string", vector.name);
    assert.deepEqual(decoded[0], vector.type === "HEX" ? vector.values[0] : vector.values, `${vector.name} decoded value`);
}

console.log(`passed ${corpus.vectors.length} shared protocol golden vectors`);
