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

package sonicws

import (
	"encoding/json"
	"errors"
	"fmt"
	"math"
	"strconv"
	"strings"
)

// Registry maps ordered packet definitions to one-byte wire keys.
type Registry struct {
	packets []*Packet
	keys    map[string]byte
}

// NewRegistry validates an ordered packet table.
func NewRegistry(packets ...*Packet) (*Registry, error) {
	if len(packets) > 254 {
		return nil, errors.New("sonicws: a registry supports at most 254 packets")
	}
	r := &Registry{packets: append([]*Packet(nil), packets...), keys: make(map[string]byte, len(packets))}
	for n, packet := range packets {
		if packet == nil {
			return nil, errors.New("sonicws: registry contains a nil packet")
		}
		if _, exists := r.keys[packet.tag]; exists {
			return nil, fmt.Errorf("sonicws: duplicate packet %q", packet.tag)
		}
		r.keys[packet.tag] = byte(n + 1)
	}
	return r, nil
}

// Len returns the number of packets.
func (r *Registry) Len() int { return len(r.packets) }

// Packet looks up a packet by tag.
func (r *Registry) Packet(tag string) (*Packet, bool) {
	key, ok := r.keys[tag]
	if !ok {
		return nil, false
	}
	return r.packets[key-1], true
}

// ByKey looks up a packet by its one-based wire key.
func (r *Registry) ByKey(key byte) (*Packet, bool) {
	if key == 0 || int(key) > len(r.packets) {
		return nil, false
	}
	return r.packets[key-1], true
}

// Key returns a packet's one-based wire key.
func (r *Registry) Key(tag string) (byte, bool) {
	key, ok := r.keys[tag]
	return key, ok
}

var schemaPacket = Packet{
	tag: "__internal_schema", object: true, autoFlatten: true,
	fields: []Field{
		{Type: UTF16, Min: 1, Max: 1},
		{Type: Bools, Min: 8, Max: 8},
		{Type: VarInt, Min: 2, Max: 510},
		{Type: UBytes, Min: 1, Max: 255},
		{Type: UVarInt, Min: 1, Max: 1},
		{Type: JSON, Min: 1, Max: 1},
		{Type: UTF16, Max: MaxValues},
		{Type: UTF16, Max: 1},
		{Type: Doubles, Max: 1},
		{Type: Doubles, Max: 1},
		{Type: Doubles, Max: 1},
	},
}

type schemaMetadata struct {
	Enums [][]uint16 `json:"enums"`
	Group *Group     `json:"group"`
}

// MarshalBinary encodes the packet table used during negotiation.
func (r *Registry) MarshalBinary() ([]byte, error) {
	if r == nil {
		return nil, errors.New("sonicws: registry is nil")
	}
	var out []byte
	for _, packet := range r.packets {
		data, err := marshalPacket(packet)
		if err != nil {
			return nil, err
		}
		out = append(out, data...)
	}
	return out, nil
}

// ParseRegistry validates and decodes a negotiated packet table.
func ParseRegistry(data []byte) (*Registry, error) {
	c := cursor{data: data}
	var packets []*Packet
	for !c.empty() {
		if len(packets) == 254 {
			return nil, protocolf("too many packets")
		}
		packet, err := parsePacket(&c)
		if err != nil {
			return nil, err
		}
		packets = append(packets, packet)
	}
	return NewRegistry(packets...)
}

func marshalPacket(p *Packet) ([]byte, error) {
	enums := make([]any, 0)
	for _, enum := range packetEnums(p) {
		encoded, err := marshalEnum(nil, enum)
		if err != nil {
			return nil, err
		}
		values := make([]any, len(encoded))
		for n, value := range encoded {
			values[n] = int(value)
		}
		enums = append(enums, values)
	}
	metadata := map[string]any{"enums": enums}
	if p.group != nil {
		group := map[string]any{
			"parent": p.group.Parent, "variant": p.group.Variant, "isParent": p.group.IsParent,
		}
		if p.group.Permutation != nil {
			group["permutation"] = anySlice(p.group.Permutation)
		}
		metadata["group"] = group
	}

	count := len(p.fields)
	ranges, types := make([]any, count*2), make([]any, count)
	for n, field := range p.fields {
		ranges[n], ranges[count+n], types[n] = int64(field.Min), int64(field.Max), uint64(field.Type)
	}
	var constructor, min, max, scale []any
	if p.constructor != "" {
		constructor = []any{p.constructor}
	}
	if p.valueMin != nil {
		min = []any{*p.valueMin}
	}
	if p.valueMax != nil {
		max = []any{*p.valueMax}
	}
	if p.quantized != nil {
		scale = []any{p.quantized.Scale}
	}
	payload, err := schemaPacket.encode([]any{
		[]any{p.tag},
		[]any{p.dontSpread, p.async, p.object, p.autoFlatten, p.compress, p.rereference, p.replay, p.quantized != nil && !p.quantized.DisableErrorTracking},
		ranges, types, []any{uint64(p.batchMillis)}, []any{metadata},
		anySlice(p.schema), constructor, min, max, scale,
	})
	if err != nil {
		return nil, err
	}
	return append(putVarint(nil, uint64(len(payload))), payload...), nil
}

func parsePacket(c *cursor) (*Packet, error) {
	size, err := c.size()
	if err != nil {
		return nil, err
	}
	payload, err := c.take(size)
	if err != nil {
		return nil, err
	}
	values, err := schemaPacket.decode(payload)
	if err != nil {
		return nil, protocolf("invalid packet definition: %v", err)
	}
	tags, flags, ranges := values[0].([]any), values[1].([]any), values[2].([]any)
	types, batches := values[3].([]any), values[4].([]any)
	metadataValues, ok := values[5].([]any)
	if len(tags) != 1 || len(flags) != 8 || len(batches) != 1 || !ok || len(metadataValues) != 1 {
		return nil, protocolf("invalid packet definition fields")
	}

	if batches[0].(uint64) > math.MaxInt32 {
		return nil, protocolf("invalid packet batching interval")
	}
	tag := tags[0].(string)
	object := flags[2].(bool)
	count := len(types)
	if count == 0 || count > 255 || len(ranges) != count*2 || (!object && count != 1) {
		return nil, protocolf("invalid packet shape for %q", tag)
	}
	metadataJSON, err := json.Marshal(metadataValues[0])
	if err != nil {
		return nil, err
	}
	var metadata schemaMetadata
	if err := json.Unmarshal(metadataJSON, &metadata); err != nil || metadata.Enums == nil {
		return nil, protocolf("invalid packet metadata for %q", tag)
	}

	fields := make([]Field, count)
	enumIndex := 0
	for n, value := range types {
		kind := Type(value.(uint64))
		min, max := ranges[n].(int64), ranges[count+n].(int64)
		if !validType(kind) || min < 0 || min > max || max > MaxValues {
			return nil, protocolf("invalid field type or range for %q", tag)
		}
		fields[n] = Field{Type: kind, Min: uint32(min), Max: uint32(max)}
		if kind != Enums {
			continue
		}
		if enumIndex == len(metadata.Enums) {
			return nil, protocolf("missing enum definition")
		}
		raw := metadata.Enums[enumIndex]
		encoded := make([]byte, len(raw))
		for i, value := range raw {
			if value > math.MaxUint8 {
				return nil, protocolf("invalid enum byte")
			}
			encoded[i] = byte(value)
		}
		enumCursor := cursor{data: encoded}
		fields[n].Enum, err = parseEnum(&enumCursor)
		if err != nil || !enumCursor.empty() {
			return nil, protocolf("invalid serialized enum for %q", tag)
		}
		enumIndex++
	}
	if enumIndex != len(metadata.Enums) {
		return nil, protocolf("unused enum definition")
	}

	names := values[6].([]any)
	schema := make([]string, len(names))
	for n, name := range names {
		schema[n] = name.(string)
	}
	constructors, mins, maxes, scales := values[7].([]any), values[8].([]any), values[9].([]any), values[10].([]any)
	if len(constructors) > 1 || len(mins) > 1 || len(maxes) > 1 || len(scales) > 1 {
		return nil, protocolf("invalid optional packet metadata for %q", tag)
	}

	config := PacketConfig{
		Tag: tag, Fields: fields, Object: object, Schema: schema, Group: metadata.Group,
		BatchMillis: uint32(batches[0].(uint64)), Replay: flags[6].(bool),
		DontSpread: flags[0].(bool), Async: flags[1].(bool), AutoFlatten: flags[3].(bool),
		Compress: flags[4].(bool), Rereference: flags[5].(bool),
	}
	if len(constructors) == 1 {
		config.Constructor = constructors[0].(string)
	}
	if len(mins) == 1 {
		value := mins[0].(float64)
		config.Min = &value
	}
	if len(maxes) == 1 {
		value := maxes[0].(float64)
		config.Max = &value
	}
	if len(scales) == 1 {
		config.Quantized = &Quantization{Scale: scales[0].(float64), DisableErrorTracking: !flags[7].(bool)}
	}
	packet, err := NewPacket(config)
	if err != nil {
		return nil, protocolf("invalid packet %q: %v", tag, err)
	}
	return packet, nil
}

func packetEnums(packet *Packet) []*Enum {
	var out []*Enum
	for _, field := range packet.fields {
		if field.Type == Enums {
			out = append(out, field.Enum)
		}
	}
	return out
}

func marshalEnum(out []byte, enum *Enum) ([]byte, error) {
	var err error
	out, err = putText(out, enum.Name)
	if err != nil {
		return nil, err
	}
	out = append(out, byte(len(enum.Values)))
	for _, value := range enum.Values {
		kind, text, err := enumText(value)
		if err != nil {
			return nil, err
		}
		encoded, err := latin1(text)
		if err != nil {
			return nil, err
		}
		out = append(out, byte(len(encoded)), kind)
		out = append(out, encoded...)
	}
	return out, nil
}

func parseEnum(c *cursor) (*Enum, error) {
	name, err := readText(c)
	if err != nil {
		return nil, err
	}
	count, err := c.byte()
	if err != nil {
		return nil, err
	}
	values := make([]any, int(count))
	for n := range values {
		size, err := c.byte()
		if err != nil {
			return nil, err
		}
		kind, err := c.byte()
		if err != nil {
			return nil, err
		}
		data, err := c.take(int(size))
		if err != nil {
			return nil, err
		}
		text := latin1String(data)
		switch kind {
		case 0:
			values[n] = text
		case 1:
			if strings.ContainsAny(text, ".eE") {
				value, err := strconv.ParseFloat(text, 64)
				if err != nil || math.IsNaN(value) || math.IsInf(value, 0) {
					return nil, protocolf("invalid enum number")
				}
				values[n] = value
			} else {
				value, err := strconv.ParseInt(text, 10, 64)
				if err != nil {
					return nil, protocolf("invalid enum number")
				}
				values[n] = value
			}
		case 2:
			if text != "true" && text != "false" {
				return nil, protocolf("invalid enum boolean")
			}
			values[n] = text == "true"
		case 3:
			values[n] = Undefined{}
		case 4:
			values[n] = nil
		default:
			return nil, protocolf("invalid enum value type %d", kind)
		}
	}
	enum := &Enum{Name: name, Values: values}
	if err := validateEnum(enum); err != nil {
		return nil, protocolf("invalid enum: %v", err)
	}
	return enum, nil
}

func enumText(value any) (byte, string, error) {
	switch value := value.(type) {
	case string:
		return 0, value, nil
	case int:
		return 1, strconv.Itoa(value), nil
	case int64:
		return 1, strconv.FormatInt(value, 10), nil
	case float64:
		if math.IsNaN(value) || math.IsInf(value, 0) {
			return 0, "", errors.New("sonicws: enum number must be finite")
		}
		return 1, strconv.FormatFloat(value, 'g', -1, 64), nil
	case bool:
		return 2, strconv.FormatBool(value), nil
	case Undefined:
		return 3, "undefined", nil
	case nil:
		return 4, "null", nil
	default:
		return 0, "", fmt.Errorf("sonicws: unsupported enum value %T", value)
	}
}

// CreateManifest encodes both packet directions for offline use.
func CreateManifest(client, server *Registry) ([]byte, error) {
	if client == nil || server == nil {
		return nil, errors.New("sonicws: manifest registries cannot be nil")
	}
	clients, err := client.MarshalBinary()
	if err != nil {
		return nil, err
	}
	servers, err := server.MarshalBinary()
	if err != nil {
		return nil, err
	}
	out := append([]byte("SWSM"), Version)
	out = putVarint(out, uint64(len(clients)))
	out = append(out, clients...)
	return append(out, servers...), nil
}

// ParseManifest decodes an offline packet manifest.
func ParseManifest(data []byte) (*Registry, *Registry, error) {
	if len(data) < 5 || string(data[:4]) != "SWSM" || data[4] != Version {
		return nil, nil, protocolf("invalid packet manifest")
	}
	c := cursor{data: data[5:]}
	size, err := c.size()
	if err != nil {
		return nil, nil, err
	}
	clients, err := c.take(size)
	if err != nil {
		return nil, nil, err
	}
	client, err := ParseRegistry(clients)
	if err != nil {
		return nil, nil, err
	}
	server, err := ParseRegistry(c.rest())
	return client, server, err
}
