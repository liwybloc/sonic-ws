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

import { copyFileSync, cpSync, mkdirSync } from "node:fs";
import { resolve } from "node:path";

const project = import.meta.dirname;
const repository = resolve(project, "../..");

copyFileSync(resolve(repository, "README.md"), resolve(project, "README.md"));
copyFileSync(resolve(repository, "LICENSE"), resolve(project, "LICENSE"));
mkdirSync(resolve(project, "bundled"), { recursive: true });
cpSync(resolve(repository, "bundled"), resolve(project, "bundled"), {
    recursive: true,
    force: true,
});
