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

export type AdapterBroadcast = {
    origin: string;
    room: string;
    packetTag: string;
    values: any[];
};

/** Cross-process room membership and broadcast contract. */
export interface SonicWSAdapter {
    start?(serverId: string, receiver: (message: AdapterBroadcast) => Promise<void>): void | Promise<void>;
    publish(message: AdapterBroadcast): void | Promise<void>;
    join(connectionId: number, room: string): void | Promise<void>;
    leave(connectionId: number, room: string): void | Promise<void>;
    disconnect(connectionId: number): void | Promise<void>;
    close?(): void | Promise<void>;
}
