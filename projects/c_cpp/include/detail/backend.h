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

#ifndef SWB_BACKEND_H
#define SWB_BACKEND_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct swb_value swb_value_t;
typedef struct swb_schema swb_schema_t;
typedef struct swb_buffer swb_buffer_t;
typedef int32_t swb_status_t;

enum {
    SWB_OK = 0, SWB_INVALID = 1, SWB_TYPE = 2,
    SWB_CODEC = 3, SWB_PANIC = 4, SWB_IO = 5, SWB_TIMEOUT = 6, SWB_AGAIN = 7, SWB_CLOSED = 8
};
enum {
    SWB_NULL = 0, SWB_UNDEFINED = 1, SWB_BOOL = 2,
    SWB_I64 = 3, SWB_U64 = 4, SWB_F32 = 5,
    SWB_F64 = 6, SWB_STRING = 7, SWB_BYTES = 8,
    SWB_ARRAY = 9, SWB_OBJECT = 10
};
/* Packet type constants follow the existing SonicWS protocol. */
enum {
    SWB_PACKET_NONE = 0, SWB_PACKET_RAW = 1,
    SWB_PACKET_ASCII = 2, SWB_PACKET_UTF16 = 3,
    SWB_PACKET_ENUMS = 4, SWB_PACKET_BYTES = 5,
    SWB_PACKET_UBYTES = 6, SWB_PACKET_SHORTS = 7,
    SWB_PACKET_USHORTS = 8, SWB_PACKET_VARINT = 9,
    SWB_PACKET_UVARINT = 10, SWB_PACKET_DELTAS = 11,
    SWB_PACKET_FLOATS = 12, SWB_PACKET_DOUBLES = 13,
    SWB_PACKET_BOOLEANS = 14, SWB_PACKET_JSON = 16,
    SWB_PACKET_HEX = 17
};

uint32_t swb_abi_version(void);
/* Valid on the calling thread until the next status-returning API call. */
const char *swb_last_error(void);

/* Output arguments must be writable, non-aliasing storage. On failure they
 * are unchanged. Do not overwrite a live owned handle without freeing it.
 * Input handles must be valid, and callers must synchronize access and free.
 * A NULL byte input is permitted only with length zero. String input is UTF-8.
 * Free functions accept NULL. Double free and use-after-free are invalid. */
void swb_value_free(swb_value_t *value);
swb_status_t swb_value_clone(const swb_value_t *, swb_value_t **out);
swb_status_t swb_value_kind(const swb_value_t *, uint32_t *out);
swb_status_t swb_value_null(swb_value_t **out);
swb_status_t swb_value_undefined(swb_value_t **out);
swb_status_t swb_value_bool(uint8_t, swb_value_t **out);
swb_status_t swb_value_i64(int64_t, swb_value_t **out);
swb_status_t swb_value_u64(uint64_t, swb_value_t **out);
swb_status_t swb_value_f32(float, swb_value_t **out);
swb_status_t swb_value_f64(double, swb_value_t **out);
swb_status_t swb_value_get_bool(const swb_value_t *, uint8_t *out);
swb_status_t swb_value_get_i64(const swb_value_t *, int64_t *out);
swb_status_t swb_value_get_u64(const swb_value_t *, uint64_t *out);
swb_status_t swb_value_get_f32(const swb_value_t *, float *out);
swb_status_t swb_value_get_f64(const swb_value_t *, double *out);
swb_status_t swb_value_string(const uint8_t *, size_t, swb_value_t **out);
swb_status_t swb_value_bytes(const uint8_t *, size_t, swb_value_t **out);
/* Borrowed, not NUL-terminated; valid until the value is freed or mutated. */
swb_status_t swb_value_view(const swb_value_t *, const uint8_t **data, size_t *len);
swb_status_t swb_value_array(swb_value_t **out);
swb_status_t swb_value_object(swb_value_t **out);
swb_status_t swb_value_len(const swb_value_t *, size_t *out);
/* Insertion copies the item; getters return new owned handles. */
swb_status_t swb_array_push(swb_value_t *, const swb_value_t *);
swb_status_t swb_array_get(const swb_value_t *, size_t, swb_value_t **out);
swb_status_t swb_object_set(swb_value_t *, const uint8_t *, size_t, const swb_value_t *);
swb_status_t swb_object_get(const swb_value_t *, const uint8_t *, size_t, swb_value_t **out);
swb_status_t swb_object_key(const swb_value_t *, size_t, swb_value_t **out);

/* Bulk numeric marshalling. Query swb_value_len before copying out. */
swb_status_t swb_array_i64(const int64_t *, size_t, swb_value_t **out);
swb_status_t swb_array_copy_i64(const swb_value_t *, int64_t *, size_t capacity);
swb_status_t swb_array_u64(const uint64_t *, size_t, swb_value_t **out);
swb_status_t swb_array_copy_u64(const swb_value_t *, uint64_t *, size_t capacity);
swb_status_t swb_array_f32(const float *, size_t, swb_value_t **out);
swb_status_t swb_array_copy_f32(const swb_value_t *, float *, size_t capacity);
swb_status_t swb_array_f64(const double *, size_t, swb_value_t **out);
swb_status_t swb_array_copy_f64(const swb_value_t *, double *, size_t capacity);

/* Internal codec descriptors, copied at construction. Object payloads are
 * positional arrays of fields; names, mapping and scheduling belong in C/C++. */
typedef struct swb_field {
    uint8_t kind;
    uint64_t min;
    uint64_t max;
    const swb_value_t *enum_values;
} swb_field_t;
swb_status_t swb_schema_create(const uint8_t *, size_t, const swb_field_t *, size_t,
                               uint8_t object, uint8_t compressed, swb_schema_t **out);
void swb_schema_free(swb_schema_t *);
swb_status_t swb_encode(const swb_schema_t *, const swb_value_t *, swb_buffer_t **out);
swb_status_t swb_validate(const swb_schema_t *, const uint8_t *, size_t);
swb_status_t swb_decode(const swb_schema_t *, const uint8_t *, size_t, swb_value_t **out);
swb_status_t swb_deflate(const uint8_t *, size_t, swb_buffer_t **out);
swb_status_t swb_inflate(const uint8_t *, size_t, size_t max_bytes, swb_buffer_t **out);
swb_status_t swb_batch_encode(const swb_value_t *, uint8_t compressed, swb_buffer_t **out);
swb_status_t swb_batch_decode(const uint8_t *, size_t, uint8_t compressed,
                              size_t max_parts, size_t max_bytes, swb_value_t **out);
void swb_buffer_free(swb_buffer_t *);
swb_status_t swb_buffer_view(const swb_buffer_t *, const uint8_t **data, size_t *len);

typedef struct swb_listener swb_listener_t;
typedef struct swb_socket swb_socket_t;
typedef struct swb_event swb_event_t;
typedef struct swb_options {
    size_t max_message_bytes;
    uint32_t queue_capacity;
    uint32_t handshake_timeout_ms;
} swb_options_t;
#define SWB_OPTIONS_DEFAULT { 1048576u, 16u, 10000u }
enum { SWB_BINARY = 1, SWB_TEXT = 2, SWB_CLOSE = 3, SWB_ERROR = 4 };
swb_status_t swb_listen(const uint8_t *, size_t, const swb_options_t *, swb_listener_t **out);
swb_status_t swb_listener_address(const swb_listener_t *, swb_buffer_t **out);
void swb_listener_free(swb_listener_t *);
swb_status_t swb_accept(const swb_listener_t *, uint32_t wait_ms, swb_socket_t **out);
swb_status_t swb_connect(const uint8_t *, size_t, const swb_options_t *, swb_socket_t **out);
/* Copies payload; success means queued, not delivered. AGAIN means retry. */
swb_status_t swb_send(const swb_socket_t *, uint32_t kind, const uint8_t *, size_t);
swb_status_t swb_close(const swb_socket_t *, uint16_t code, const uint8_t *, size_t);
/* wait_ms == 0: nonblocking; AGAIN means empty. Terminal event is returned once. */
swb_status_t swb_poll(const swb_socket_t *, uint32_t wait_ms, swb_event_t **out);
swb_status_t swb_event_view(const swb_event_t *, uint32_t *kind, uint16_t *code,
                            const uint8_t **data, size_t *len);
void swb_event_free(swb_event_t *);
/* Immediate abort; use close and poll first for graceful shutdown. */
void swb_socket_free(swb_socket_t *);
#ifdef __cplusplus
}
#endif
#endif
