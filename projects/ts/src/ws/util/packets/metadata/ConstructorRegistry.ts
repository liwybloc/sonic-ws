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

export type PacketConstructor<T = any> = new (values: Record<string, any>) => T;

const constructors = new Map<string, PacketConstructor>();

/** Registers a local class that packet schema metadata may reference by name. */
export function RegisterPacketConstructor<T extends PacketConstructor>(constructor: T): T {
    const name = constructor.name;
    if (!name) throw new Error("Packet constructors must have a stable class name");
    const existing = constructors.get(name);
    if (existing && existing !== constructor)
        throw new Error(`A different packet constructor named "${name}" is already registered`);
    constructors.set(name, constructor);
    return constructor;
}

/** Removes a registered packet class, primarily for tests and hot reload. */
export function UnregisterPacketConstructor(name: string): void {
    constructors.delete(name);
}

/** @internal */
export function resolvePacketConstructor(name: string): PacketConstructor {
    const constructor = constructors.get(name);
    if (!constructor)
        throw new Error(`Packet constructor "${name}" is not registered locally. Call RegisterPacketConstructor(${name}) before decoding.`);
    return constructor;
}
