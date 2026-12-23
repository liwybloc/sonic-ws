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

import assert from "node:assert/strict";
import { mkdtemp, readFile, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
const {
    SonicWS,
    SonicWSServer,
    PacketType,
    CreatePacket,
    CreateObjPacket,
    CreateEnumPacket,
    CreatePacketGroup,
    VariantPermutation,
    DefineEnum,
    WrapEnum,
    RegisterPacketConstructor,
    CreatePacketManifest,
    LoadPacketManifest,
    ValidatePacketSchema,
    AssertPacketSchema,
    PacketLogger,
    SonicMetrics,
} = await import("../dist/index.js");
const { encodeNative, encodeNativeBatch, loadNativeCore } = await import("../dist/native/wrapper.js");

const referenceCore = loadNativeCore();
for (const values of [
    [-2147483648, -129, -1, 0, 1, 127, 128, 2147483647],
    [2147483648, 4294967295], // wasm-bindgen saturates out-of-range signed inputs
]) {
    assert.deepEqual(
        [...encodeNative(PacketType.VARINT, values)],
        [...referenceCore.encodeSigned(PacketType.VARINT, values)],
        "JS VARINT fast path diverged from the Rust/WASM reference",
    );
}
const unsignedValues = [0, 1, 127, 128, 255, 16384, 4294967295];
assert.deepEqual(
    [...encodeNative(PacketType.UVARINT, unsignedValues)],
    [...referenceCore.encodeUnsigned(PacketType.UVARINT, unsignedValues)],
    "JS UVARINT fast path diverged from the Rust/WASM reference",
);
const batchPayloads = [new Uint8Array(), Uint8Array.from([1, 2, 3]), new Uint8Array(130).fill(7)];
assert.deepEqual(
    [...encodeNativeBatch(batchPayloads, false)],
    [...referenceCore.encodeBatch(batchPayloads, false)],
    "JS batch framing fast path diverged from the Rust/WASM reference",
);

for (const noDataRange of [false, true]) {
    const packet = CreateObjPacket({
        tag: `boolean-codec-${noDataRange}`,
        types: [PacketType.BOOLEANS],
        dataMaxes: [8],
        dataMins: [8],
        noDataRange,
        gzipCompression: false,
    });

    const flags = [false, true, false, true, false, true, false, true];
    const encoded = await packet.processSend([flags]);
    const label = `BOOLEANS (noDataRange=${noDataRange})`;

    console.log(`${label}: encoded ${encoded.length} bytes`);

    assert(encoded.length <= 16, `${label}: excessive encoded size`);

    console.log("Raw encoded bytes:", [...encoded]);
    console.log("Schema bounds:", packet.dataMin, packet.dataMax);

    const decoded = packet.processReceive(encoded, null);

    console.log(`${label}: decoded ${decoded[0].length} booleans`);

    assert.equal(decoded[0].length, flags.length, `${label}: incorrect boolean count`);
    assert.deepEqual(decoded, [flags], `${label}: roundtrip mismatch`);

    console.log(`ok - ${label}`);
}

class C2SMovement {
    constructor({ x, y, z }) { this.x = x; this.y = y; this.z = z; }
}
RegisterPacketConstructor(C2SMovement);

const mixedEnum = DefineEnum("e2e-mixed", ["alpha", 7, true, null, undefined]);
const objectEnum = DefineEnum("e2e-object", ["left", "right"]);

const cases = [
    { name: "none", create: tag => CreatePacket({ tag, type: PacketType.NONE, dataMin: 0, dataMax: 0 }), send: [], expected: [undefined] },
    { name: "raw", create: tag => CreatePacket({ tag, type: PacketType.RAW, dataMin: 4, dataMax: 4 }), send: [0, 1, 128, 255], expected: [Uint8Array.from([0, 1, 128, 255])] },
    { name: "ascii", create: tag => CreatePacket({ tag, type: PacketType.STRINGS_ASCII, dataMin: 3, dataMax: 3 }), send: ["hello world", "SonicWS", ""], expected: ["hello world", "SonicWS", ""] },
    { name: "utf16", create: tag => CreatePacket({ tag, type: PacketType.STRINGS_UTF16, dataMin: 4, dataMax: 4 }), send: ["another😂", "𐍈", "𝄞", "🧪"], expected: ["another😂", "𐍈", "𝄞", "🧪"] },
    { name: "enums", create: tag => CreateEnumPacket({ tag, enumData: mixedEnum, dataMin: 5, dataMax: 5 }), send: mixedEnum.values.map(value => WrapEnum(mixedEnum.tag, value)), expected: [...mixedEnum.values] },
    { name: "bytes", create: tag => CreatePacket({ tag, type: PacketType.BYTES, dataMin: 5, dataMax: 5 }), send: [-128, -1, 0, 1, 127], expected: [-128, -1, 0, 1, 127] },
    { name: "ubytes", create: tag => CreatePacket({ tag, type: PacketType.UBYTES, dataMin: 4, dataMax: 4 }), send: [0, 1, 254, 255], expected: [0, 1, 254, 255] },
    { name: "shorts", create: tag => CreatePacket({ tag, type: PacketType.SHORTS, dataMin: 5, dataMax: 5 }), send: [-32768, -1, 0, 1, 32767], expected: [-32768, -1, 0, 1, 32767] },
    { name: "ushorts", create: tag => CreatePacket({ tag, type: PacketType.USHORTS, dataMin: 4, dataMax: 4 }), send: [0, 1, 65534, 65535], expected: [0, 1, 65534, 65535] },
    { name: "varint", create: tag => CreatePacket({ tag, type: PacketType.VARINT, dataMin: 5, dataMax: 5 }), send: [-2147483648, -1, 0, 1, 2147483647], expected: [-2147483648, -1, 0, 1, 2147483647] },
    { name: "uvarint", create: tag => CreatePacket({ tag, type: PacketType.UVARINT, dataMin: 7, dataMax: 7 }), send: [0, 1, 127, 128, 255, 16384, 4294967295], expected: [0, 1, 127, 128, 255, 16384, 4294967295] },
    { name: "deltas", create: tag => CreatePacket({ tag, type: PacketType.DELTAS, dataMin: 8, dataMax: 8 }), send: [-50, -25, 1, 2, 1000, 1004, 1004, -5], expected: [-50, -25, 1, 2, 1000, 1004, 1004, -5] },
    { name: "floats", create: tag => CreatePacket({ tag, type: PacketType.FLOATS, dataMin: 5, dataMax: 5 }), send: [0, 1.5, -1.5, 958412.128498, 1e-10], expected: [0, 1.5, -1.5, Math.fround(958412.128498), Math.fround(1e-10)] },
    { name: "doubles", create: tag => CreatePacket({ tag, type: PacketType.DOUBLES, dataMin: 5, dataMax: 5 }), send: [0, 1.5, -1.5, 958412.128498, Infinity], expected: [0, 1.5, -1.5, 958412.1284979999, Infinity] },
    { name: "booleans", create: tag => CreatePacket({ tag, type: PacketType.BOOLEANS, dataMin: 9, dataMax: 9 }), send: [true, false, true, false, true, false, true, false, true], expected: [true, false, true, false, true, false, true, false, true] },
    { name: "json", create: tag => CreatePacket({ tag, type: PacketType.JSON, dataMin: 1, dataMax: 1 }), send: [{ ok: true, nested: [1, "two", false, null] }], expected: [{ ok: true, nested: [1, "two", false, null] }] },
    { name: "hex", create: tag => CreatePacket({ tag, type: PacketType.HEX, dataMin: 1, dataMax: 3 }), send: ["00abff"], expected: ["00abff"] },
    {
        name: "object",
        create: tag => CreateObjPacket({
            tag,
            types: [PacketType.STRINGS_ASCII, PacketType.BOOLEANS, PacketType.BYTES, objectEnum, PacketType.JSON],
            dataMins: [2, 3, 3, 2, 1],
            dataMaxes: [2, 3, 3, 2, 1],
            gzipCompression: false,
        }),
        send: [["hello", "world"], [true, false, true], [-1, 0, 1], [WrapEnum(objectEnum.tag, "right"), WrapEnum(objectEnum.tag, "left")], [{ json: true }]],
        expected: [["hello", "world"], [true, false, true], [-1, 0, 1], ["right", "left"], [{ json: true }]],
    },
    {
        name: "batch",
        create: tag => CreatePacket({ tag, type: PacketType.UVARINT, dataMin: 3, dataMax: 3, dataBatching: 10, maxBatchSize: 4, gzipCompression: true }),
        send: [7, 128, 16384],
        expected: [7, 128, 16384],
    },
    {
        name: "schema",
        create: tag => CreatePacket({ tag, type: PacketType.VARINT, schema: ["dx", "dy", "dz"], dataMin: 3, dataMax: 3 }),
        send: [{ dx: 1, dy: 2, dz: 3 }],
        expected: [{ dx: 1, dy: 2, dz: 3 }],
    },
    {
        name: "flatten",
        create: tag => CreatePacket({ tag, type: PacketType.VARINT, schema: ["id", "x"], autoFlatten: true }),
        send: [[{ id: 1, x: 10 }, { id: 2, x: 20 }]],
        expected: [[{ id: 1, x: 10 }, { id: 2, x: 20 }]],
    },
    {
        name: "transpose",
        create: tag => CreateObjPacket({ tag, types: [PacketType.VARINT, PacketType.STRINGS_ASCII], schema: ["x", "label"], autoTranspose: true, noDataRange: true }),
        send: [[{ x: 1, label: "one" }, { x: 2, label: "two" }]],
        expected: [[{ x: 1, label: "one" }, { x: 2, label: "two" }]],
    },
    {
        name: "quantized",
        create: tag => CreatePacket({ tag, type: PacketType.SHORTS, schema: ["dx", "dy", "dz"], dataMin: 3, dataMax: 3, quantized: { scale: 100 }, min: -1, max: 1 }),
        send: [{ dx: .5, dy: 0, dz: -.5 }],
        expected: [{ dx: .5, dy: 0, dz: -.5 }],
    },
    {
        name: "constructed",
        create: tag => CreatePacket({ tag, type: PacketType.VARINT, schema: ["x", "y", "z"], dataMax: 3, constructor: C2SMovement }),
        send: [new C2SMovement({ x: 3, y: 4, z: 5 })],
        expected: [new C2SMovement({ x: 3, y: 4, z: 5 })],
    },
];

function makePackets(prefix) {
    return [
        ...cases.map(testCase => testCase.create(`${prefix}_${testCase.name}`)),
        ...CreatePacketGroup({ tag: `${prefix}_movement`, variants: {
            move: { type: PacketType.VARINT, schema: ["dx", "dy", "dz"], dataMin: 3, dataMax: 3 },
        } }),
        ...CreatePacketGroup({
            tag: `${prefix}_permutation`,
            variants: VariantPermutation.WASD(),
            defaults: { type: PacketType.SHORTS, dataMin: 1, dataMax: 1 },
        }),
    ];
}

function normalize(value) {
    if (value instanceof Uint8Array) return [...value];
    if (Array.isArray(value)) return value.map(normalize);
    if (value && typeof value === "object")
        return Object.fromEntries(Object.entries(value).map(([key, nested]) => [key, normalize(nested)]));
    return value;
}

function expectPacket(register, tag, expected) {
    return new Promise((resolve, reject) => {
        register(tag, (...received) => {
            try {
                assert.deepStrictEqual(normalize(received), normalize(expected), tag);
                console.log(`ok - ${tag}`);
                resolve();
            } catch (error) {
                reject(error);
            }
        });
    });
}

function withTimeout(promise, milliseconds, label) {
    return Promise.race([
        promise,
        new Promise((_, reject) => setTimeout(() => reject(new Error(`Timed out: ${label}`)), milliseconds)),
    ]);
}

let server;
let client;
const sendErrors = [];
const adapterEvents = [];
const metrics = new SonicMetrics();
const adapter = {
    start(serverId, receiver) { this.serverId = serverId; this.receiver = receiver; },
    publish(message) { adapterEvents.push(["publish", message]); },
    join(id, room) { adapterEvents.push(["join", id, room]); },
    leave(id, room) { adapterEvents.push(["leave", id, room]); },
    disconnect(id) { adapterEvents.push(["disconnect", id]); },
};

try {
    server = new SonicWSServer({
        clientPackets: makePackets("client"),
        serverPackets: makePackets("server"),
        websocketOptions: { port: 0, host: "127.0.0.1" },
        sonicServerSettings: {
            checkForUpdates: false,
            heartbeat: true,
            heartbeatIntervalMs: 1_000,
            heartbeatTimeoutMs: 500,
        },
        onSendError: (error, context) => {
            sendErrors.push({ error, context });
            metrics.recordSendError(context.packetTag);
        },
        adapter,
    });
    server.addMiddleware(metrics);

    await withTimeout(new Promise(resolve => server.on_ready(resolve)), 5_000, "server listen");
    const address = server.wss.address();
    assert(address && typeof address !== "string");

    let canceledTimeoutFired = false;
    const canceledTimeout = server.setTimeout(() => { canceledTimeoutFired = true; }, 10);
    server.clearTimeout(canceledTimeout);
    await new Promise(resolve => globalThis.setTimeout(resolve, 20));
    assert.equal(canceledTimeoutFired, false, "cleared server timeout fired");

    await withTimeout(new Promise(resolve => {
        let calls = 0;
        const interval = server.setInterval(() => {
            calls++;
            if (calls === 2) {
                server.clearInterval(interval);
                resolve();
            }
        }, 5);
    }), 1_000, "server interval");

    await withTimeout(new Promise(resolve => {
        server.setTimeout(resolve, 5);
    }), 1_000, "server timeout");

    const connectionPromise = new Promise(resolve => server.on_connect(resolve));
    client = new SonicWS(`ws://127.0.0.1:${address.port}`);

    const clientReceives = cases.map(testCase => expectPacket(
        (tag, listener) => client.on(tag, listener),
        `server_${testCase.name}`,
        testCase.expected,
    ));

    await withTimeout(Promise.all([
        connectionPromise,
        new Promise(resolve => client.on_ready(resolve)),
    ]), 5_000, "client handshake");

    const connection = await connectionPromise;
    const packetLogs = [];
    client.addMiddleware(new PacketLogger({ logger: entry => packetLogs.push(entry) }));
    connection.addMiddleware(new PacketLogger({ logger: entry => packetLogs.push(entry) }));
    client.addMiddleware(metrics);
    connection.addMiddleware(metrics);
    connection.state.player = { id: 7 };
    assert.deepEqual(connection.state.player, { id: 7 });
    connection.respond("client_schema", ({ dx, dy, dz }) => ({ sum: dx + dy + dz }));
    client.respond("server_schema", ({ dx, dy, dz }) => ({ sum: dx + dy + dz }));
    assert.deepEqual(await client.request("client_schema", { dx: 2, dy: 3, dz: 4 }), { sum: 9 });
    assert.deepEqual(await connection.request("server_schema", { dx: 4, dy: 5, dz: 6 }), { sum: 15 });
    connection.join("world:one");
    assert(connection.getRooms().has("world:one"));
    assert(adapterEvents.some(event => event[0] === "join" && event[2] === "world:one"));
    const clientRawSends = [];
    const serverRawSends = [];
    client.raw_onsend(data => clientRawSends.push(Uint8Array.from(data)));
    connection.raw_onsend(data => serverRawSends.push(Uint8Array.from(data)));
    await withTimeout(new Promise(resolve => {
        const inspect = data => {
            if (data.length === 1 && data[0] === 0) resolve();
        };
        client.raw_onsend(inspect);
    }), 2_500, "CONTROL heartbeat acknowledgement");
    assert(!client.isClosed(), "heartbeat acknowledgement keeps the connection alive");
    const serverReceives = cases.map(testCase => expectPacket(
        (tag, listener) => connection.on(tag, listener),
        `client_${testCase.name}`,
        testCase.expected,
    ));
    const serverParent = new Promise(resolve => connection.on("client_movement", value => {
        assert.deepEqual(value, { variant: "move", payload: { dx: 8, dy: 9, dz: 10 } }); resolve();
    }));
    const clientParent = new Promise(resolve => client.on("server_movement", value => {
        assert.deepEqual(value, { variant: "move", payload: { dx: 5, dy: 6, dz: 7 } }); resolve();
    }));
    const childReceive = new Promise(resolve => client.on("server_movement.move", value => {
        assert.deepEqual(value, { dx: 5, dy: 6, dz: 7 }); resolve();
    }));
    const serverPermutation = new Promise(resolve => connection.on("client_permutation", value => {
        assert.deepEqual(value, {
            variant: "W,A", payload: [5],
            permutation: { W: true, A: true, S: false, D: false },
        });
        resolve();
    }));
    const clientPermutation = new Promise(resolve => client.on("server_permutation", value => {
        assert.deepEqual(value, {
            variant: "S,D", payload: [6],
            permutation: { W: false, A: false, S: true, D: true },
        });
        resolve();
    }));

    for (const testCase of cases) await client.send(`client_${testCase.name}`, ...testCase.send);
    for (const testCase of cases) await connection.send(`server_${testCase.name}`, ...testCase.send);
    await client.sendVariant("client_movement", "move", { dx: 8, dy: 9, dz: 10 });
    await connection.sendVariant("server_movement", "move", { dx: 5, dy: 6, dz: 7 });
    await client.sendPermutation("client_permutation", { W: true, A: true, S: false, D: false }, 5);
    await connection.sendPermutation("server_permutation", [false, false, true, true], 6);

    await withTimeout(Promise.all([
        ...clientReceives, ...serverReceives, serverParent, clientParent, childReceive,
        serverPermutation, clientPermutation,
    ]), 10_000, "packet roundtrips");

    let rejectNextClientRaw = true;
    connection.addMiddleware({
        onReceive_pre(tag) {
            if (tag !== "client_raw" || !rejectNextClientRaw) return false;
            rejectNextClientRaw = false;
            return true;
        },
    });
    const serverUnlocked = new Promise(resolve => connection.on("client_raw", resolve));
    await client.send("client_raw", 1, 1, 1, 1);
    await client.send("client_raw", 2, 2, 2, 2);
    await withTimeout(serverUnlocked, 2_000, "server middleware rejection lock release");

    let rejectNextServerRaw = true;
    client.addMiddleware({
        onReceive_pre(tag) {
            if (tag !== "server_raw" || !rejectNextServerRaw) return false;
            rejectNextServerRaw = false;
            return true;
        },
    });
    const clientUnlocked = new Promise(resolve => client.on("server_raw", resolve));
    await connection.send("server_raw", 1, 1, 1, 1);
    await connection.send("server_raw", 2, 2, 2, 2);
    await withTimeout(clientUnlocked, 2_000, "client middleware rejection lock release");

    const roomReceive = new Promise(resolve => client.on("server_schema", value => {
        if (value.dx === 11) resolve();
    }));
    await server.broadcastRoom("world:one", "server_schema", { dx: 11, dy: 12, dz: 13 });
    await withTimeout(roomReceive, 2_000, "room broadcast");
    assert(adapterEvents.some(event => event[0] === "publish" && event[1].room === "world:one"));
    assert(clientRawSends.length >= cases.length, "client raw_onsend did not observe sends");
    assert(serverRawSends.length >= cases.length, "server raw_onsend did not observe sends");
    assert.equal(CreatePacket({ tag: "rate16", rateLimit: 65_535 }).rateLimit, 65_535);
    const mapped = CreatePacket({ tag: "mapped", type: PacketType.VARINT, schema: ["x", "y"], dataMin: 2, dataMax: 2 });
    assert.deepEqual([...await mapped.processSend(mapped.prepareSend([{ x: 4, y: 5 }]))], [...await mapped.processSend([4, 5])]);
    assert.throws(() => mapped.prepareSend([{ x: 1 }]), /missing schema field/i);
    assert.throws(() => mapped.prepareSend([{ x: 1, y: 2, z: 3 }]), /unknown schema field/i);
    const repeated = CreatePacket({ tag: "repeated", type: PacketType.VARINT, schema: ["x", "y"], autoFlatten: true });
    assert.throws(() => repeated.finishReceive([1, 2, 3]), /not divisible/i);
    const bounded = CreatePacket({ tag: "bounded", type: PacketType.VARINT, min: -2, max: 2 });
    assert.throws(() => bounded.prepareSend([3]), /exceeds maximum/i);
    assert.throws(() => bounded.finishReceive([3]), /exceeds maximum/i);
    const quantized = CreatePacket({ tag: "wire-q", type: PacketType.SHORTS, quantized: { scale: 100 }, min: -1, max: 1 });
    assert.deepEqual(quantized.prepareSend([.5, -.5]), [50, -50]);
    const feedback = CreatePacket({ tag: "feedback", type: PacketType.VARINT, quantized: { scale: 1024 } });
    assert.equal(feedback.quantized.trackError, true);
    assert.equal(feedback.prepareSend([1.5283], 1)[0], 1565);
    assert.equal(feedback.prepareSend([1.5283], 2)[0], 1565, "quantization error leaked between connections");
    let wireSum = 1565;
    for (let index = 1; index < 1000; index++) wireSum += feedback.prepareSend([1.5283], 1)[0];
    assert(Math.abs(wireSum / 1024 - 1528.3) <= .5 / 1024, "error feedback did not preserve the cumulative value");
    const stateless = CreatePacket({ tag: "stateless-q", type: PacketType.VARINT, quantized: { scale: 1024, trackError: false } });
    assert.deepEqual([stateless.prepareSend([1.5283])[0], stateless.prepareSend([1.5283])[0]], [1565, 1565]);
    const group = CreatePacketGroup({ tag: "movement", variants: { still: { type: PacketType.NONE }, move: { type: PacketType.VARINT, schema: ["dx", "dy", "dz"], dataMin: 3, dataMax: 3 } } });
    assert.deepEqual(group.map(packet => packet.tag), ["movement", "movement.still", "movement.move"]);
    assert.equal(group[0].type, PacketType.NONE);
    assert.equal(group[0].variant, "");
    assert.deepEqual(await group[0].listen(new Uint8Array(), null), [{ variant: "", payload: undefined }, false]);
    const directional = CreatePacketGroup({
        tag: "directional",
        variants: ["W", "A", "S", "D"],
        defaults: { type: PacketType.SHORTS },
    });
    assert.deepEqual(directional.map(packet => packet.tag), [
        "directional", "directional.W", "directional.A", "directional.S", "directional.D",
    ]);
    assert(directional.slice(1).every(packet => packet.type === PacketType.SHORTS));
    const overridden = CreatePacketGroup({
        tag: "overridden",
        variants: { W: {}, A: { type: PacketType.SHORTS } },
        defaults: { type: PacketType.USHORTS },
    });
    assert.equal(overridden[1].type, PacketType.USHORTS);
    assert.equal(overridden[2].type, PacketType.SHORTS);
    const delegated = CreatePacketGroup({
        tag: "delegated",
        variants: ["v1", "v2"],
        delegate: { type: PacketType.UBYTES },
    });
    assert(delegated.slice(1).every(packet => packet.type === PacketType.UBYTES));
    assert.throws(
        () => CreatePacketGroup({ tag: "missing-defaults", variants: ["v1"] }),
        /require defaults/i,
    );
    assert.throws(
        () => CreatePacketGroup({
            tag: "conflicting-defaults",
            variants: ["v1"],
            defaults: { type: PacketType.BYTES },
            delegate: { type: PacketType.UBYTES },
        }),
        /both defaults and delegate/i,
    );
    assert.throws(
        () => CreatePacketGroup({
            tag: "duplicate-variants",
            variants: ["v1", "v1"],
            defaults: { type: PacketType.BYTES },
        }),
        /duplicate variant/i,
    );
    const wasdPermutation = VariantPermutation.WASD();
    assert.deepEqual(wasdPermutation.generate(), ["W", "A", "S", "D", "W,A", "W,D", "S,A", "S,D"]);
    assert.equal(wasdPermutation.resolve({ W: true, A: true, S: false, D: false }), "W,A");
    assert.equal(wasdPermutation.resolve([false, true, true, false]), "S,A");
    assert.deepEqual(wasdPermutation.expand("W,A"), { W: true, A: true, S: false, D: false });
    assert.throws(() => wasdPermutation.resolve([true, false, true, false]), /opposite/i);
    const permutationGroup = CreatePacketGroup({
        tag: "permutation",
        variants: wasdPermutation,
        defaults: { type: PacketType.SHORTS, dataMin: 1, dataMax: 1 },
    });
    assert.deepEqual(permutationGroup.map(packet => packet.tag), [
        "permutation", "permutation.W", "permutation.A", "permutation.S", "permutation.D",
        "permutation.W,A", "permutation.W,D", "permutation.S,A", "permutation.S,D",
    ]);
    assert.deepEqual(permutationGroup[5].permutation(), { W: true, A: true, S: false, D: false });
    const restoredPermutation = LoadPacketManifest(CreatePacketManifest({
        clientPackets: permutationGroup,
        serverPackets: [],
    })).clientPackets;
    assert.deepEqual(restoredPermutation[5].permutation(), { W: true, A: true, S: false, D: false });
    const constructedPacket = CreatePacket({ tag: "constructed-unit", type: PacketType.VARINT, schema: ["x", "y", "z"], dataMax: 3, constructor: C2SMovement });
    assert.equal(constructedPacket.constructorName, "C2SMovement");
    assert(constructedPacket.finishReceive([1, 2, 3]) instanceof C2SMovement);
    const replayedPacket = CreatePacket({ tag: "replayed", type: PacketType.VARINT, replay: true });
    assert.equal(replayedPacket.replay, true);
    const serializedReplay = Uint8Array.from(replayedPacket.serialize());
    const [restoredReplay, consumed] = replayedPacket.constructor.deserialize(serializedReplay, 0, false);

    assert.equal(restoredReplay.replay, true);
    assert.equal(consumed, serializedReplay.length);
    assert.throws(() => CreatePacket({ tag: "invalid-replay", replay: true, dataBatching: 1 }), /replay.*batching/i);
    const manifest = LoadPacketManifest(CreatePacketManifest({ clientPackets: [mapped], serverPackets: [replayedPacket] }));
    assert.deepEqual(manifest.clientPackets.map(value => value.tag), ["mapped"]);
    assert.deepEqual(manifest.serverPackets.map(value => value.tag), ["replayed"]);
    assert.equal(await connection.sendSafe("not-a-packet"), false);
    assert.equal(await server.broadcastSafe("not-a-packet"), false);
    assert.equal(sendErrors.length, 2);
    assert.equal(sendErrors[0].context.packetTag, "not-a-packet");
    assert.throws(() => AssertPacketSchema([mapped, mapped]), /duplicate packet tag/i);
    assert(ValidatePacketSchema([mapped]).errors.length === 0);
    assert.throws(() => client.setBackpressureLimits({ volatileAtBytes: 10, closeAtBytes: 5 }), /backpressure/i);
    assert.equal(await client.sendVolatile("client_none"), true);
    client.setBackpressureLimits({ volatileAtBytes: 0, closeAtBytes: 16 * 1024 * 1024 });
    assert.equal(await client.sendVolatile("client_none"), false, "volatile send was not dropped under configured pressure");
    metrics.recordVolatileDrop("client_none");
    client.setBackpressureLimits({ volatileAtBytes: 1024 * 1024, closeAtBytes: 16 * 1024 * 1024 });
    assert(packetLogs.some(entry => entry.direction === "send" && entry.bytes > 0));
    assert(packetLogs.some(entry => entry.direction === "receive" && entry.bytes > 0));
    const metricsSnapshot = metrics.snapshot();
    assert(metricsSnapshot.sent.client_none.packets >= 1);
    assert(metricsSnapshot.received.client_none.packets >= 1);
    assert(metricsSnapshot.broadcasts.server_schema.packets >= 1);
    assert.equal(metricsSnapshot.sendErrors["not-a-packet"], 2);
    assert.equal(metricsSnapshot.volatileDrops.client_none, 1);
    const manifestDir = await mkdtemp(join(tmpdir(), "sonic-ws-manifest-"));
    try {
        const manifestPath = join(manifestDir, "serialized.bin");
        const typesPath = join(manifestDir, "serialized.d.ts");
        await server.serializePackets({ path: manifestPath, typesPath });
        const manifestBytes = await readFile(manifestPath);
        const generatedTypes = await readFile(typesPath, "utf8");
        assert.deepEqual(
            LoadPacketManifest(new Uint8Array(manifestBytes)).serverPackets.map(packet => packet.tag),
            server.serverPackets.getPackets().map(packet => packet.tag),
        );
        assert(generatedTypes.includes("export type SonicWSPacketTypes"));
        assert(generatedTypes.includes('"server_schema"'));
        assert(generatedTypes.includes('"dx": number'));
    } finally {
        await rm(manifestDir, { recursive: true, force: true });
    }
    console.log(`passed ${cases.length * 2} packet roundtrips across ${cases.length} packet definitions`);
} finally {
    if (client && !client.isClosed()) {
        const closed = new Promise(resolve => client.on_close(resolve));
        client.close();
        await withTimeout(closed, 2_000, "client close").catch(() => undefined);
    }
    if (server) {
        let shutdownTimerFired = false;
        server.setTimeout(() => { shutdownTimerFired = true; }, 10);
        await new Promise(resolve => server.shutdown(() => resolve()));
        await new Promise(resolve => globalThis.setTimeout(resolve, 20));
        assert.equal(shutdownTimerFired, false, "server timeout survived shutdown");
    }
}

await import("./test_recovery.mjs");
await import("./test_malformed.mjs");
await import("./test_cli.mjs");
