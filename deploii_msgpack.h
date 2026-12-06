#ifndef DEPLOII_MSGPACK_H
#define DEPLOII_MSGPACK_H

#include "pxt.h"

/*
 * MessagePack encoding and decoding of Deploii messages, using the CMP library (cmp.c/cmp.h).
 */

// ---------------------------------------------------------------------------
// Sending (micro:bit -> Deploii)
// ---------------------------------------------------------------------------

/*
 * Encode a value for a Deploii datastream as MessagePack, the same message the Arduino
 * library's send() produces with MSGPACK_DEFINE_MAP(id, data): a map with one entry,
 *
 *   { "<datastream id>": value }
 *
 * TypeScript values become: null/undefined -> nil, boolean -> bool,
 * whole number in int32 range -> smallest int, other number -> float 32 (like an Arduino float),
 * string -> str, Buffer -> bin, array -> array (nested up to DEPLOII_ENCODE_MAX_DEPTH),
 * anything else -> its text form as str.
 *
 * On success returns DEPLOII_OK and sets *out to a malloc'd buffer of *outSize bytes,
 * which the caller must free(). Otherwise returns DEPLOII_ERR_TOO_LARGE (more than
 * DEPLOII_SEND_MAX_SIZE bytes) or DEPLOII_ERR_ENCODE (lists nested too deep), and *out is NULL.
 */
int deploii_encode_message(String id, TValue value, uint8_t **out, size_t *outSize);

// ---------------------------------------------------------------------------
// Receiving (Deploii -> micro:bit)
// ---------------------------------------------------------------------------

/*
 * Decode a MessagePack message from Deploii into a TypeScript array:
 *
 *   [moduleId, data, cardId, type, protocol]   (indexes DEPLOII_MSG_* in deploii_config.h)
 *
 * Like the Arduino library's msgStruct, the message must be a map with string keys, and the
 * fields are taken by position: the first pair is moduleId, the second data, and so on.
 * Key names are not checked. Missing fields are undefined, extra pairs are skipped.
 *
 * Values become TypeScript values: nil -> null, bool -> boolean, integers/floats -> number,
 * str -> string, bin -> Buffer, array -> array, map -> array of [key, value, key, value, ...],
 * ext -> undefined. (The Arduino library only accepts strings; any type works here.)
 *
 * Returns NULL if the message is not valid MessagePack or not a map.
 */
RefCollection *deploii_decode_message(const uint8_t *data, size_t size);

#endif // DEPLOII_MSGPACK_H
