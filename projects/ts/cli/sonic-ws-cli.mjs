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

import { readFile } from "node:fs/promises";

const COLORS = {
    reset: "\x1b[0m",
    bold: "\x1b[1m",
    cyan: "\x1b[36m",
    green: "\x1b[32m",
    yellow: "\x1b[33m",
    gray: "\x1b[90m",
    red: "\x1b[31m"
};

function color(text, ...styles) {
    return styles.map(style => COLORS[style]).join("") + text + COLORS.reset;
}

const COL_TRUE  = color("true", "yellow");
const COL_FALSE = color("false", "yellow");

async function main() {
    const [command, ...args] = process.argv.slice(2);

    switch (command) {
        case "determine": {
            const preferVarint = args.includes("--prefer-varint");
            const preferUtf = args.includes("--prefer-utf");
            const positionalArgs = args.filter(arg => arg !== "--prefer-varint" && arg !== "--prefer-utf");

            console.log(await determine(...positionalArgs, preferVarint, preferUtf));
            break;
        }

        default:
            console.log("Usage: sonic-ws <command>");
            break;
    }
}

function preferredNumberTypes(values, preferVarint) {
    const types = numberTypes(values);

    if (!preferVarint) return types;

    if (types.includes("VARINT")) return ["VARINT"];
    if (types.includes("UVARINT")) return ["UVARINT"];

    return types.filter(type => type === "FLOATS" || type === "DOUBLES");
}

function preferredStringTypes(values, preferUtf) {
    return preferUtf ? ["STRINGS"] : stringTypes(values);
}

function numberTypes(values) {
    values = Array.isArray(values) ? values : Object.values(values);
    if (!values.length || !values.every(Number.isFinite)) {
        throw new Error("Expected finite numeric values.");
    }

    const min = Math.min(...values);
    const max = Math.max(...values);

    const types = [];

    if (values.every(Number.isSafeInteger)) {
        if (min >= -128 && max <= 127) types.push('BYTES');
        if (min >= 0 && max <= 255) types.push('UBYTES');

        if (min >= -32768 && max <= 32767) types.push('SHORTS');
        if (min >= 0 && max <= 65535) types.push('USHORTS');

        if (min >= -281474976710656 && max <= 281474976710655) types.push('VARINT');
        if (min >= 0 && max <= 562949953421311) types.push('UVARINT');
    }

    if (values.every(value => Math.fround(value) === value)) {
        types.push('FLOATS');
    }

    types.push('DOUBLES');

    return types;
}

function stringTypes(values) {
    return values.every(str => Array.from(str).every(char => char.charCodeAt(0) <= 255)) ? ["STRINGS_ASCII", "STRINGS"] : ["STRINGS"];
}

const DESC_WATERMARK = "Use this if your values are always: ";
function describe(type) {
    switch(type) {

        // number types
        case "BYTES":
            return DESC_WATERMARK + "Numbers between -128 and 127 (bytes)";
        case "UBYTES":
            return DESC_WATERMARK + "Numbers between 0 and 255 (unsigned bytes)";
        case "SHORTS":
            return DESC_WATERMARK + "Numbers between -32768 and 32767 (shorts)";
        case "USHORTS":
            return DESC_WATERMARK + "Numbers between 0 and 65535 (unsigned shorts)";
        case "VARINT":
            return DESC_WATERMARK + "Numbers between -281474976710656 and 281474976710655 (varints)";
        case "UVARINT":
            return DESC_WATERMARK + "Numbers between 0 and 562949953421311 (unsigned varints)";
        case "FLOATS":
            return DESC_WATERMARK + "32-bit floating point numbers";
        case "DOUBLES":
            return DESC_WATERMARK + "64-bit floating point numbers";

        // boolean types
        case "BOOLEANS":
            return DESC_WATERMARK + "Boolean values (true or false)";

        // string types
        case "STRINGS_ASCII":
            return DESC_WATERMARK + "Strings only containing ASCII characters (0-255 code points). Minor benefit from Huffman encoding";
        case "STRINGS":
            return DESC_WATERMARK + "Strings potentially or definitely containing any Unicode characters";

        // case "NULL":
        //     return DESC_WATERMARK + "Null values";
        // case "UNDEFINED":
        //     return DESC_WATERMARK + "Undefined values";
        
        default:
            return "Unknown type";
    }
}

function singlePacketStr(tag, type, dataMax, dataMin, fields, autoFlatten) {
    return color(describe(type), "gray") + "\n" +
        color(`CreatePacket`, "cyan", "bold") +
        `({ tag: ${color(`"${tag}"`, "green")}, ` +
        `type: ${color(`PacketType.${type.toUpperCase()}`, "cyan")}, ` +
        `dataMax: ${color(dataMax, "yellow")}, ` +
        (dataMin != dataMax ? `dataMin: ${color(dataMin, "yellow")}, ` : "") +
        (fields.length > 0 ? `schema: ${color(JSON.stringify(fields), "green")}, ` : "") +
        (autoFlatten ? `autoFlatten: ${COL_TRUE}\n` : "")
        + "})\n" + color("Otherwise:\n", "gray");
}

function createSinglePacket(tag, type, values, dataMax, dataMin, fields, autoFlatten, preferVarint = false, preferUtf = false) {
    function createSingleForTypes(types) {
        let results = "";

        for (const type of types) {
            results += singlePacketStr(tag, type, dataMax, dataMin, fields, autoFlatten) + "\n";
        }

        return results.substring(0, results.length - color("Otherwise:\n", "gray").length - 2);
    }

    switch (type) {
        case "number":
            return createSingleForTypes(preferredNumberTypes(values, preferVarint));
        case "string":
            return createSingleForTypes(preferredStringTypes(values, preferUtf));
        case "null":
            return createSingleForTypes(["NULL"]);
        case "undefined":
            return createSingleForTypes(["UNDEFINED"]);
        case "boolean":
            return createSingleForTypes(["BOOLEANS"]);
    }
}

function createObjectPacket(tag, types, values, fields, autoFlatten, preferVarint = false, preferUtf = false) {
    const typeOptions = types.map(type => {
        switch (type) {
            case "number":
                return preferredNumberTypes(values[type], preferVarint);
            case "string":
                return preferredStringTypes(values[type], preferUtf);
            case "boolean":
                return ["BOOLEANS"];
            case "null":
                return ["NULL"];
            case "undefined":
                return ["UNDEFINED"];
            default:
                throw new Error(`Unsupported type: ${type}`);
        }
    });

    let combinations = [[]];

    for (const options of typeOptions) {
        combinations = combinations.flatMap(combination =>
            options.map(option => [...combination, option])
        );
    }

    const dataMax = JSON.stringify(Object.values(values).map(k => k.length));
    const dataMin = dataMax;

    const results = combinations.map(combination => {
        const descriptions = combination.map(type => describe(type)).join("\n");

        const packetTypes = combination
            .map(type => color(`PacketType.${type}`, "cyan"))
            .join(", ");

        return color(descriptions, "gray") + "\n" +
            color("CreateObjPacket", "cyan", "bold") +
            `({ tag: ${color(`"${tag}"`, "green")}, ` +
            `types: [${packetTypes}], ` +
            `dataMax: ${color(dataMax, "yellow")}, ` +
            (dataMin !== dataMax ? `dataMin: ${color(dataMin, "yellow")}, ` : "") +
            (fields.length > 0 ? `schema: ${color(JSON.stringify(fields), "green")}, ` : "") +
            (autoFlatten ? `autoFlatten: ${COL_TRUE}, ` : "") +
            "})";
    });

    return results.join("\n\n" + color("Otherwise:\n", "gray"));
}

function groupObjectByType(data) {
    const groups = new Map();

    for (const [key, value] of Object.entries(data)) {
        const type = typeof value;

        if (!groups.has(type)) {
            groups.set(type, []);
        }

        groups.get(type).push([key, value]);
    }

    const types = [...groups.keys()];
    const schema = [];
    const valueMap = {};

    for (const [type, entries] of groups) {
        valueMap[type] = entries.map(([, value]) => value);
        schema.push(...entries.map(([key]) => key));
    }

    return [types, valueMap, schema];
}

async function determine(tag, input, preferVarint = false, preferUtf = false) {
    console.log(color("Input:", "cyan", "bold"), color(input, "green"));
    try {
        const data = JSON.parse(input);

        switch(typeof data) {
            case 'number':
            case 'string':
            case 'boolean':
            // case 'undefined':
                return createSinglePacket(tag, typeof data, [data], 1, 1, [], false, preferVarint, preferUtf);
            case 'object': {
                // if(data === null) return createSinglePacket(tag, typeof data, [data], 1, 1, [], false, preferVarint, preferUtf);

                if(Array.isArray(data)) {
                    if(data.length === 0) {
                        return "Cannot determine type for empty array.";
                    }
                    
                    const types = new Set(data.map(value => typeof value));
                    if(types.size == 1) {
                        const type = types.values().next().value;
                        return createSinglePacket(tag, type, data, data.length, data.length, [], false, preferVarint, preferUtf);
                    }

                    if(data.every(value => ['number', 'string', 'boolean', 'undefined'].includes(typeof value) || (typeof value === 'object' && value === null))) {
                        const valueMap = {};
                        data.forEach(value => (valueMap[typeof value] ??= []).push(value));

                        return createObjectPacket(tag, Array.from(types), valueMap, [], false, preferVarint, preferUtf);
                    }

                    return "Cannot resolve array.";
                }

                const values = Object.values(data);
                const types = new Set(values.map(value => typeof value));

                if(types.size == 1) {
                    const type = types.values().next().value;
                    return createSinglePacket(tag, type, data, values.length, values.length, Object.keys(data), false, preferVarint, preferUtf);
                }

                return createObjectPacket(tag, ...groupObjectByType(data), false, preferVarint, preferUtf);
            }
        }

        return "unknown";
    } catch (error) {
        if (error.message.includes("JSON")) {
            throw new Error(`Invalid JSON input: ${error.message} -- if you are trying to send a string, please try '"string"' instead of "string"`);
        }
    }
}

main().catch(error => {
    console.error(color(`Error: ${error.message}`, "red"));
    process.exitCode = 1;
});
