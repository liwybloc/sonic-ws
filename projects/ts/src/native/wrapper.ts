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

import { PacketType } from "../ws/packets/PacketType";
import { EnumPackage, EnumValue } from "../ws/util/enums/EnumType";
import { VERSION } from "../version";

const CDN_RELEASE = "https://cdn.jsdelivr.net/gh/liwybloc/sonic-ws/release";
const CDN_WASM = `${CDN_RELEASE}/bundle.wasm`;
const CDN_VERSION = `${CDN_RELEASE}/version`;

export interface SonicNativeCore {
    encodeSigned(kind: number, values: number[]): Uint8Array;
    decodeSigned(kind: number, data: Uint8Array): number[];
    encodeUnsigned(kind: number, values: number[]): Uint8Array;
    decodeUnsigned(kind: number, data: Uint8Array): number[];
    encodeFloats(kind: number, values: number[]): Uint8Array;
    decodeFloats(kind: number, data: Uint8Array): number[];
    encodeStrings(kind: number, values: string[]): Uint8Array;
    decodeStrings(kind: number, data: Uint8Array): string[];
    encodeBooleans(values: boolean[]): Uint8Array;
    decodeBooleans(data: Uint8Array, count: number): boolean[];
    decodeRaw(data: Uint8Array): Uint8Array;
    encodeHex(value: string): Uint8Array;
    decodeHex(data: Uint8Array): string;
    frameObject(sectors: Uint8Array[]): Uint8Array;
    unframeObject(data: Uint8Array, fieldCount: number): Uint8Array[];
    encodeBatch(payloads: Uint8Array[], compress: boolean): Uint8Array;
    decodeBatch(
        data: Uint8Array,
        compressed: boolean,
        maxBatchSize: number,
        maxOutputSize?: number,
    ): Uint8Array[];
    deflateRaw(data: Uint8Array): Uint8Array;
    inflateRaw(data: Uint8Array, maxOutputSize?: number): Uint8Array;
    validateEncoded(
        kind: number,
        data: Uint8Array,
        min: number,
        max: number,
        compressed: boolean,
        batched: boolean,
        maxBatchSize?: number,
    ): void;
    validateEnum(data: Uint8Array, enumSize: number, min: number, max: number): void;
    validateObject(
        data: Uint8Array,
        kinds: number[],
        minimums: number[],
        maximums: number[],
        enumSizes: number[],
    ): void;
}

export interface NativeObjectSchema {
    types: readonly PacketType[];
    dataMins: readonly number[];
    dataMaxes: readonly number[];
    enumData?: readonly EnumPackage[];
}

let loadedCore: SonicNativeCore | undefined;
let wasmInitialization: Promise<SonicNativeCore> | undefined;

function buffer(data: Uint8Array): Uint8Array {
    if (typeof Buffer !== "undefined") {
        return Buffer.from(data.buffer, data.byteOffset, data.byteLength);
    }

    return new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
}

function values<T>(input: T | readonly T[]): T[] {
    return Array.isArray(input) ? [...input] : [input as T];
}

function assertNativeCore(value: Partial<SonicNativeCore>): asserts value is SonicNativeCore {
    const required: (keyof SonicNativeCore)[] = [
        "encodeSigned",
        "decodeSigned",
        "encodeUnsigned",
        "decodeUnsigned",
        "encodeFloats",
        "decodeFloats",
        "encodeStrings",
        "decodeStrings",
        "encodeBooleans",
        "decodeBooleans",
        "decodeRaw",
        "encodeHex",
        "decodeHex",
        "frameObject",
        "unframeObject",
        "encodeBatch",
        "decodeBatch",
        "deflateRaw",
        "inflateRaw",
        "validateEncoded",
        "validateEnum",
        "validateObject",
    ];
    const missing = required.filter(name => typeof value[name] !== "function");
    if (missing.length > 0) {
        throw new Error(`Invalid SonicWS codec module; missing: ${missing.join(", ")}`);
    }
}

/** Injects a codec implementation, primarily for tests. */
export function setNativeCore(core: SonicNativeCore): void {
    assertNativeCore(core);
    loadedCore = core;
}

function fetchUrl(input: RequestInfo | URL): string {
    if (typeof input === "string") return input;
    if (input instanceof URL) return input.href;
    return input.url;
}

async function isWasm(response: Response): Promise<boolean> {
    if (!response.ok) return false;
    const bytes = new Uint8Array(await response.clone().arrayBuffer());
    return bytes.length >= 4
        && bytes[0] === 0x00
        && bytes[1] === 0x61
        && bytes[2] === 0x73
        && bytes[3] === 0x6d;
}

async function fetchCdnWasm(fetcher: typeof fetch): Promise<Response> {
    const versionResponse = await fetcher(CDN_VERSION, { cache: "no-store" });
    if (!versionResponse.ok) {
        throw new Error(`Unable to verify SonicWS CDN protocol version (${versionResponse.status})`);
    }

    const remoteVersion = Number((await versionResponse.text()).trim());
    if (!Number.isInteger(remoteVersion) || remoteVersion !== VERSION) {
        throw new Error(`SonicWS CDN protocol mismatch: expected ${VERSION}, received ${String(remoteVersion)}`);
    }

    const wasmResponse = await fetcher(CDN_WASM);
    if (!await isWasm(wasmResponse)) {
        throw new Error("SonicWS CDN returned an invalid WASM module");
    }

    return wasmResponse;
}

async function initializeBrowserWasm(): Promise<SonicNativeCore> {
    const originalFetch = window.fetch.bind(window);
    window.fetch = (async (input: RequestInfo | URL, init?: RequestInit) => {
        const url = fetchUrl(input);
        if (url === CDN_WASM || !new URL(url, window.location.href).pathname.endsWith("/bundle.wasm")) {
            return originalFetch(input, init);
        }

        try {
            const local = await originalFetch(input, init);
            if (await isWasm(local)) return local;
        } catch {
            // a missing local file is handled by the version-checked CDN fallback
        }

        return fetchCdnWasm(originalFetch);
    }) as typeof fetch;

    try {
        const wasm = await import(/* webpackMode: "eager" */ "./wasm/pkg/sonic_ws_core.js");
        setNativeCore(wasm as unknown as SonicNativeCore);
        return loadedCore!;
    } finally {
        window.fetch = originalFetch;
    }
}

/** Loads and selects the webpack-compatible browser WASM implementation. */
export function initializeWasmCore(): Promise<SonicNativeCore> {
    if (loadedCore) return Promise.resolve(loadedCore);
    if (wasmInitialization) return wasmInitialization;

    wasmInitialization = (async () => {
        if (typeof window !== "undefined") return initializeBrowserWasm();
        const wasm = (eval("require") as NodeJS.Require)("./wasm/node/sonic_ws_core.js");
        setNativeCore(wasm as unknown as SonicNativeCore);
        return loadedCore!;
    })().finally(() => {
        wasmInitialization = undefined;
    });
    return wasmInitialization;
}

/** Loads the packaged Node-target WASM codec synchronously. */
export function loadNativeCore(): SonicNativeCore {
    if (loadedCore) return loadedCore;
    if (typeof window !== "undefined") {
        throw new Error("SonicWS codec is not initialized; await initializeWasmCore() in browsers.");
    }

    try {
        const wasm = (eval("require") as NodeRequire)("./wasm/node/sonic_ws_core.js") as Partial<SonicNativeCore>;
        assertNativeCore(wasm);
        loadedCore = wasm;
        return wasm;
    } catch (error) {
        const message = error instanceof Error ? error.message : String(error);
        throw new Error(`Unable to load the packaged SonicWS Node WASM codec: ${message}`);
    }
}

function enumIndex(pkg: EnumPackage, value: EnumValue): number {
    const index = pkg.values.findIndex((candidate: unknown) => candidate === value
        || (typeof candidate === "number" && typeof value === "number"
            && Number.isNaN(candidate) && Number.isNaN(value)));
    if (index < 0) throw new Error(`Value ${String(value)} does not exist in enum ${pkg.tag}`);
    return index;
}

/**
 * Encode the protocol's 32-bit integer varints without crossing the WASM
 * boundary. This is the dominant path for small movement packets and large
 * flattened snapshots. Decoding and all less-common codecs remain in Rust.
 */
function encodeIntegerVarints(input: number | number[], signed: boolean): Uint8Array {
    const source = values(input);
    const output = new Uint8Array(source.length * 5);
    let offset = 0;
    for (let index = 0; index < source.length; index++) {
        const original = source[index];
        if (!Number.isInteger(original) || !Number.isFinite(original)) {
            throw new TypeError(`${signed ? "VARINT" : "UVARINT"} requires integer values`);
        }
        if (!signed && (original < 0 || original > 0xffffffff)) {
            throw new RangeError("UVARINT value must be between 0 and 4294967295");
        }

        const integer = signed
            ? Math.max(-0x80000000, Math.min(0x7fffffff, original))
            : original;
        let value = signed
            ? (((integer | 0) << 1) ^ ((integer | 0) >> 31)) >>> 0
            : integer;
        do {
            let byte = value % 128;
            value = Math.floor(value / 128);
            if (value !== 0) byte |= 0x80;
            output[offset++] = byte;
        } while (value !== 0);
    }

    // slice returns an exact backing store and avoids retaining scratch capacity
    return output.slice(0, offset);
}

export function encodeNative(
    type: PacketType,
    input: unknown,
    enumData?: EnumPackage,
    core = loadNativeCore(),
): Uint8Array {
    switch (type) {
        case PacketType.NONE:
            if (input != null && (!Array.isArray(input) || input.length !== 0)) {
                throw new TypeError("NONE only accepts null, undefined, or an empty array");
            }
            return new Uint8Array(0);
        case PacketType.RAW:
        case PacketType.JSON:
            if (!(input instanceof Uint8Array) && !Array.isArray(input)) {
                const label = type === PacketType.JSON ? "JSON wire data" : "RAW";
                throw new TypeError(`${label} requires a Uint8Array or number array`);
            }
            return input instanceof Uint8Array ? buffer(input) : Uint8Array.from(input as number[]);
        case PacketType.BYTES:
        case PacketType.SHORTS:
        case PacketType.DELTAS:
            return core.encodeSigned(type, values(input as number | number[]));
        case PacketType.VARINT:
            return encodeIntegerVarints(input as number | number[], true);
        case PacketType.UBYTES:
        case PacketType.USHORTS:
            return core.encodeUnsigned(type, values(input as number | number[]));
        case PacketType.UVARINT:
            return encodeIntegerVarints(input as number | number[], false);
        case PacketType.FLOATS:
        case PacketType.DOUBLES:
            return core.encodeFloats(type, values(input as number | number[]));
        case PacketType.STRINGS_ASCII:
        case PacketType.STRINGS_UTF16:
            return core.encodeStrings(type, values(input as string | string[]));
        case PacketType.BOOLEANS:
            return core.encodeBooleans(values(input as boolean | boolean[]));
        case PacketType.HEX: {
            const hex = Array.isArray(input) ? input[0] : input;
            if (typeof hex !== "string") {
                throw new TypeError("HEX requires one string");
            }
            return core.encodeHex(hex);
        }
        case PacketType.ENUMS:
            if (!enumData) {
                throw new Error("ENUMS requires an EnumPackage");
            }
            return Uint8Array.from(
                values(input as EnumValue | EnumValue[]).map(value => enumIndex(enumData, value)),
            );
        default:
            throw new Error(`Unknown packet type: ${type}`);
    }
}

export function decodeNative(
    type: PacketType,
    data: Uint8Array,
    dataMax = 0xffffffff,
    enumData?: EnumPackage,
    core = loadNativeCore(),
): unknown {
    const input = buffer(data);
    switch (type) {
        case PacketType.NONE:
            if (data.byteLength !== 0) {
                throw new Error("NONE packet contains data");
            }
            return undefined;
        case PacketType.RAW:
        case PacketType.JSON:
            return core.decodeRaw(input);
        case PacketType.BYTES:
        case PacketType.SHORTS:
        case PacketType.VARINT:
        case PacketType.DELTAS:
            return core.decodeSigned(type, input);
        case PacketType.UBYTES:
        case PacketType.USHORTS:
        case PacketType.UVARINT:
            return core.decodeUnsigned(type, input);
        case PacketType.FLOATS:
        case PacketType.DOUBLES:
            return core.decodeFloats(type, input);
        case PacketType.STRINGS_ASCII:
        case PacketType.STRINGS_UTF16:
            return core.decodeStrings(type, input);
        case PacketType.BOOLEANS:
            return core.decodeBooleans(input, dataMax);
        case PacketType.HEX:
            return core.decodeHex(input);
        case PacketType.ENUMS:
            if (!enumData) {
                throw new Error("ENUMS requires an EnumPackage");
            }
            return [...data].map(index => {
                if (index >= enumData.values.length) {
                    throw new Error(`Enum index ${index} is out of range`);
                }
                return enumData.values[index];
            });
        default:
            throw new Error(`Unknown packet type: ${type}`);
    }
}

export function validateNative(
    type: PacketType,
    data: Uint8Array,
    dataMin: number,
    dataMax: number,
    options: { compressed?: boolean; batched?: boolean; maxBatchSize?: number; enumData?: EnumPackage } = {},
    core = loadNativeCore(),
): void {
    if (type === PacketType.ENUMS) {
        if (!options.enumData) {
            throw new Error("ENUMS requires an EnumPackage");
        }

        core.validateEnum(buffer(data), options.enumData.values.length, dataMin, dataMax);
        return;
    }

    core.validateEncoded(
        type,
        buffer(data),
        dataMin,
        dataMax,
        options.compressed ?? false,
        options.batched ?? false,
        options.maxBatchSize,
    );
}

export function encodeNativeObject(
    schema: NativeObjectSchema,
    fields: readonly unknown[],
    core = loadNativeCore(),
): Uint8Array {
    if (fields.length !== schema.types.length) {
        throw new Error("Object field count does not match schema");
    }

    let enumIndex = 0;
    const sectors = schema.types.map((type, index) => encodeNative(
        type,
        fields[index],
        type === PacketType.ENUMS ? schema.enumData?.[enumIndex++] : undefined,
        core,
    ));

    return core.frameObject(sectors);
}

export function decodeNativeObject(
    schema: NativeObjectSchema,
    data: Uint8Array,
    core = loadNativeCore(),
): unknown[] {
    const sectors = core.unframeObject(buffer(data), schema.types.length);
    let enumIndex = 0;

    return sectors.map((sector, index) => decodeNative(
        schema.types[index],
        sector,
        schema.dataMaxes[index],
        schema.types[index] === PacketType.ENUMS
            ? schema.enumData?.[enumIndex++]
            : undefined,
        core,
    ));
}

export function validateNativeObject(
    schema: NativeObjectSchema,
    data: Uint8Array,
    core = loadNativeCore(),
): void {
    core.validateObject(
        buffer(data),
        [...schema.types],
        [...schema.dataMins],
        [...schema.dataMaxes],
        (schema.enumData ?? []).map(enumPackage => enumPackage.values.length),
    );
}

export function encodeNativeBatch(
    payloads: readonly Uint8Array[],
    compressed: boolean,
    core = loadNativeCore(),
): Uint8Array {
    if (!compressed) {
        let size = 0;
        for (const payload of payloads) {
            let length = payload.byteLength;
            size += length + 1;

            while (length >= 128) {
                size++;
                length = Math.floor(length / 128);
            }
        }

        const output = new Uint8Array(size);
        let offset = 0;

        for (const payload of payloads) {
            let length = payload.byteLength;
            do {
                let byte = length % 128;
                length = Math.floor(length / 128);
                if (length !== 0) byte |= 0x80;
                output[offset++] = byte;
            } while (length !== 0);

            output.set(payload, offset);
            offset += payload.byteLength;
        }

        return output;
    }

    return core.encodeBatch(payloads.map(buffer), compressed);
}

export function decodeNativeBatch(
    data: Uint8Array,
    compressed: boolean,
    maxBatchSize = 0,
    maxOutputSize?: number,
    core = loadNativeCore(),
): Uint8Array[] {
    const nativeLimit = Number.isFinite(maxBatchSize) && maxBatchSize > 0 ? maxBatchSize : 0;
    return core.decodeBatch(buffer(data), compressed, nativeLimit, maxOutputSize);
}

export function deflateNative(data: Uint8Array, core = loadNativeCore()): Uint8Array {
    return core.deflateRaw(buffer(data));
}

export function inflateNative(data: Uint8Array, maxOutputSize?: number, core = loadNativeCore()): Uint8Array {
    return core.inflateRaw(buffer(data), maxOutputSize);
}
