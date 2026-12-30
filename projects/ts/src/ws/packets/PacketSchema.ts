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

import { EnumPackage } from "../util/enums/EnumType";
import { ArguableType } from "../util/packets/PacketUtils";
import { ImpactType, Packet } from "./Packets";
import { PacketType } from "./PacketType";

function convertType(type: ArguableType, enumData: EnumPackage[]): PacketType {
    if (!(type instanceof EnumPackage)) return type;

    enumData.push(type);
    return PacketType.ENUMS;
}

export class PacketSchema<T extends (PacketType | readonly PacketType[])> {
    public type: ImpactType<T, PacketType>;
    public enumData: EnumPackage[] = [];

    public dataMax: ImpactType<T, number>;
    public dataMin: ImpactType<T, number>;

    public dataBatching: number;
    public maxBatchSize: number;

    public rateLimit: number;

    public dontSpread: boolean = false;
    public autoFlatten: boolean = false;

    public async: boolean = false;
    public rereference: boolean = false;
    public gzipCompression: boolean = false;

    public object: boolean;
    public fields?: readonly string[];
    public quantized?: { scale: number; trackError?: boolean };
    public valueMin?: number;
    public valueMax?: number;
    public group?: { parent: string; variant: string; isParent: boolean; permutation?: readonly string[] };
    public constructorName?: string;
    public replay: boolean;

    constructor(
        object: boolean,
        type: ImpactType<T, ArguableType>,
        async: boolean,
        dataMin: ImpactType<T, number>,
        dataMax: ImpactType<T, number>,
        rateLimit: number,
        dontSpread: boolean,
        autoFlatten: boolean,
        rereference: boolean,
        dataBatching: number,
        maxBatchSize: number,
        gzipCompression: boolean,
        fields?: readonly string[],
        quantized?: { scale: number; trackError?: boolean },
        valueMin?: number,
        valueMax?: number,
        group?: PacketSchema<T>['group'],
        constructorName?: string,
        replay: boolean = false,
    ) {
        this.object = object;
        this.async = async;
        this.dataMin = dataMin;
        this.dataMax = dataMax;
        this.rateLimit = rateLimit;
        this.dontSpread = dontSpread;
        this.autoFlatten = autoFlatten;
        this.rereference = rereference;
        this.dataBatching = dataBatching;
        this.maxBatchSize = maxBatchSize;
        this.gzipCompression = gzipCompression;
        this.fields = fields ? [...fields] : undefined;
        this.quantized = quantized ? { ...quantized } : undefined;
        this.valueMin = valueMin;
        this.valueMax = valueMax;
        this.group = group ? { ...group } : undefined;
        this.constructorName = constructorName;
        this.replay = replay;

        this.type = (
            object
                ? (type as ArguableType[]).map(value => convertType(value, this.enumData))
                : convertType(type as ArguableType, this.enumData)
        ) as ImpactType<T, PacketType>;
    }

    testObject<PST extends PacketSchema<T>, Async extends boolean>(packet: Packet<PacketType | readonly PacketType[], PST, Async>): packet is Packet<PacketType[], PacketSchema<PacketType[]>, Async> {
        return this.object;
    }
}