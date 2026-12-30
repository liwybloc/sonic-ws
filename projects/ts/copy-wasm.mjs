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

import { cp, mkdir } from "node:fs/promises";
import { resolve } from "node:path";

const [sourceName, destinationName] = process.argv.slice(2);

if (!sourceName || !destinationName) {
    throw new Error("usage: node copy-wasm.mjs <node|pkg> <destination>");
}

const source = resolve("src/native/wasm", sourceName);
const destination = resolve(destinationName);

await mkdir(destination, { recursive: true });
await cp(source, destination, { recursive: true });
