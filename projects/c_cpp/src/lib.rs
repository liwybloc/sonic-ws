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

mod error;
mod memory;
mod value;
mod codec;
mod transport;

#[unsafe(no_mangle)]
pub extern "C" fn swb_abi_version() -> u32 { 1 }

#[unsafe(no_mangle)]
pub extern "C" fn sonic_ws_version() -> u32 { 20400 }

#[cfg(test)]
mod tests;
