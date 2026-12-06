#include "deploii_msgpack.h"
#include "deploii_config.h"
#include "cmp.h"

#include <math.h>
#include <stdlib.h>

using namespace pxt;

// ===========================================================================
// Encoding: TypeScript values -> MessagePack (send)
// ===========================================================================

// ---------------------------------------------------------------------------
// CMP writer over a memory buffer.
// With data == NULL it only counts bytes, so the message can be measured first
// and then written into a buffer of exactly the right size.
// ---------------------------------------------------------------------------

struct MemWriter
{
    uint8_t *data;
    size_t size;
    size_t pos;
};

static size_t memWrite(cmp_ctx_t *ctx, const void *src, size_t count)
{
    MemWriter *w = (MemWriter *)ctx->buf;
    if (count > w->size - w->pos)
        return 0; // CMP treats a short write as failure
    if (w->data != NULL)
        memcpy(w->data + w->pos, src, count);
    w->pos += count;
    return count;
}

// ---------------------------------------------------------------------------
// TypeScript values -> MessagePack
// ---------------------------------------------------------------------------

// The only way a CMP write fails here is running out of room
#define WRITE(call) ((call) ? DEPLOII_OK : DEPLOII_ERR_TOO_LARGE)

static int writeString(cmp_ctx_t *ctx, String s)
{
    if (s == NULL)
        return WRITE(cmp_write_str(ctx, "", 0));
    return WRITE(cmp_write_str(ctx, s->getUTF8Data(), s->getUTF8Size()));
}

static int writeNumber(cmp_ctx_t *ctx, TValue v)
{
    if (isInt(v))
        return WRITE(cmp_write_integer(ctx, numValue(v)));

    // Boxed number: whole numbers in int32 range are sent as integers, the rest as
    // float 32 like the Arduino library (NaN and infinity fail the checks and stay floats)
    NUMBER d = toDouble((TNumber)v);
    if (d == floor(d) && d >= -2147483648.0 && d <= 2147483647.0)
        return WRITE(cmp_write_integer(ctx, (int64_t)d));
    return WRITE(cmp_write_float(ctx, (float)d));
}

static int writeValue(cmp_ctx_t *ctx, TValue v, int depth)
{
    if (v == TAG_UNDEFINED || v == TAG_NULL)
        return WRITE(cmp_write_nil(ctx));
    if (v == TAG_TRUE || v == TAG_FALSE)
        return WRITE(cmp_write_bool(ctx, v == TAG_TRUE));

    ValType type = valType(v);
    if (type == ValType::Number)
        return writeNumber(ctx, v);
    if (type == ValType::String)
        return writeString(ctx, (String)v);

    VTable *vt = getAnyVTable(v);
    if (vt != NULL && vt->classNo == BuiltInType::RefCollection)
    {
        // Also stops a list that contains itself
        if (depth >= DEPLOII_ENCODE_MAX_DEPTH)
            return DEPLOII_ERR_ENCODE;

        RefCollection *list = (RefCollection *)v;
        uint32_t n = list->length();
        if (!cmp_write_array(ctx, n))
            return DEPLOII_ERR_TOO_LARGE;
        for (uint32_t i = 0; i < n; i++)
        {
            int r = writeValue(ctx, list->getAt(i), depth + 1);
            if (r != DEPLOII_OK)
                return r;
        }
        return DEPLOII_OK;
    }
    if (vt != NULL && vt->classNo == BuiltInType::BoxedBuffer)
    {
        Buffer b = (Buffer)v;
        return WRITE(cmp_write_bin(ctx, b->data, (uint32_t)b->length));
    }

    // Anything else (images, sprites, ...) is sent as its text form.
    // The new string is used right away, before anything else is allocated.
    return writeString(ctx, numops::toString(v));
}

static int writeMessage(MemWriter *writer, String id, TValue value)
{
    cmp_ctx_t ctx;
    cmp_init(&ctx, writer, NULL, NULL, memWrite);

    if (!cmp_write_map(&ctx, 1))
        return DEPLOII_ERR_TOO_LARGE;
    int r = writeString(&ctx, id);
    if (r != DEPLOII_OK)
        return r;
    return writeValue(&ctx, value, 0);
}

// ---------------------------------------------------------------------------
// Top-level message
// ---------------------------------------------------------------------------

int deploii_encode_message(String id, TValue value, uint8_t **out, size_t *outSize)
{
    *out = NULL;
    *outSize = 0;

    // Pass 1: measure
    MemWriter counter = {NULL, DEPLOII_SEND_MAX_SIZE, 0};
    int r = writeMessage(&counter, id, value);
    if (r != DEPLOII_OK)
        return r;

    // Pass 2: write. The buffer is plain malloc memory, so the garbage collector
    // can't move or free it while BLE sending sleeps between packets.
    uint8_t *data = (uint8_t *)malloc(counter.pos);
    if (data == NULL)
        return DEPLOII_ERR_TOO_LARGE;
    MemWriter writer = {data, counter.pos, 0};
    r = writeMessage(&writer, id, value);
    if (r != DEPLOII_OK)
    {
        free(data);
        return r;
    }

    *out = data;
    *outSize = writer.pos;
    return DEPLOII_OK;
}

// ===========================================================================
// Decoding: MessagePack -> TypeScript values (receive)
// ===========================================================================

// ---------------------------------------------------------------------------
// CMP reader over a memory buffer
// ---------------------------------------------------------------------------

struct MemReader
{
    const uint8_t *data;
    size_t size;
    size_t pos;
};

static bool memRead(cmp_ctx_t *ctx, void *out, size_t count)
{
    MemReader *r = (MemReader *)ctx->buf;
    if (count > r->size - r->pos)
        return false;
    memcpy(out, r->data + r->pos, count);
    r->pos += count;
    return true;
}

static bool memSkip(cmp_ctx_t *ctx, size_t count)
{
    MemReader *r = (MemReader *)ctx->buf;
    if (count > r->size - r->pos)
        return false;
    r->pos += count;
    return true;
}

// Point at the next `count` bytes in the buffer without copying them
static const char *memTake(cmp_ctx_t *ctx, size_t count)
{
    MemReader *r = (MemReader *)ctx->buf;
    if (count > r->size - r->pos)
        return NULL;
    const char *p = (const char *)(r->data + r->pos);
    r->pos += count;
    return p;
}

// ---------------------------------------------------------------------------
// MessagePack -> TypeScript values
// ---------------------------------------------------------------------------

static TValue decodeValue(cmp_ctx_t *ctx, int depth, bool *ok);

// Decode `count` values into a new TypeScript array
static TValue decodeList(cmp_ctx_t *ctx, uint32_t count, int depth, bool *ok)
{
    if (depth >= DEPLOII_DECODE_MAX_DEPTH)
    {
        // Too deep: skip the contents
        for (uint32_t i = 0; i < count && *ok; i++)
            decodeValue(ctx, depth + 1, ok);
        return TAG_UNDEFINED;
    }

    RefCollection *list = Array_::mk();
    registerGCObj(list); // keep alive while the elements are allocated
    for (uint32_t i = 0; i < count && *ok; i++)
    {
        TValue item = decodeValue(ctx, depth + 1, ok);
        if (*ok)
            Array_::push(list, item);
    }
    unregisterGCObj(list);
    return (TValue)list;
}

static TValue decodeValue(cmp_ctx_t *ctx, int depth, bool *ok)
{
    cmp_object_t obj;
    if (!cmp_read_object(ctx, &obj))
    {
        *ok = false;
        return TAG_UNDEFINED;
    }

    switch (obj.type)
    {
    case CMP_TYPE_NIL:
        return TAG_NULL;

    case CMP_TYPE_BOOLEAN:
        return fromBool(obj.as.boolean);

    case CMP_TYPE_POSITIVE_FIXNUM:
    case CMP_TYPE_UINT8:
        return fromInt(obj.as.u8);
    case CMP_TYPE_UINT16:
        return fromInt(obj.as.u16);
    case CMP_TYPE_UINT32:
        return obj.as.u32 <= 0x7fffffff ? fromInt((int)obj.as.u32) : fromDouble((NUMBER)obj.as.u32);
    case CMP_TYPE_UINT64:
        return fromDouble((NUMBER)obj.as.u64);

    case CMP_TYPE_NEGATIVE_FIXNUM:
    case CMP_TYPE_SINT8:
        return fromInt(obj.as.s8);
    case CMP_TYPE_SINT16:
        return fromInt(obj.as.s16);
    case CMP_TYPE_SINT32:
        return fromInt(obj.as.s32);
    case CMP_TYPE_SINT64:
        return fromDouble((NUMBER)obj.as.s64);

    case CMP_TYPE_FLOAT:
        return fromDouble((NUMBER)obj.as.flt);
    case CMP_TYPE_DOUBLE:
        return fromDouble((NUMBER)obj.as.dbl);

    case CMP_TYPE_FIXSTR:
    case CMP_TYPE_STR8:
    case CMP_TYPE_STR16:
    case CMP_TYPE_STR32:
    {
        const char *p = memTake(ctx, obj.as.str_size);
        if (p == NULL)
        {
            *ok = false;
            return TAG_UNDEFINED;
        }
        return (TValue)mkString(p, (int)obj.as.str_size);
    }

    case CMP_TYPE_BIN8:
    case CMP_TYPE_BIN16:
    case CMP_TYPE_BIN32:
    {
        const char *p = memTake(ctx, obj.as.bin_size);
        if (p == NULL)
        {
            *ok = false;
            return TAG_UNDEFINED;
        }
        return (TValue)mkBuffer(p, (int)obj.as.bin_size);
    }

    case CMP_TYPE_FIXARRAY:
    case CMP_TYPE_ARRAY16:
    case CMP_TYPE_ARRAY32:
        return decodeList(ctx, obj.as.array_size, depth, ok);

    case CMP_TYPE_FIXMAP:
    case CMP_TYPE_MAP16:
    case CMP_TYPE_MAP32:
        // Static TypeScript has no dynamic objects: a map becomes [key, value, key, value, ...]
        return decodeList(ctx, obj.as.map_size * 2, depth, ok);

    default:
        // ext types (cmp_read_object has read the header, skip the payload)
        if (!memSkip(ctx, obj.as.ext.size))
            *ok = false;
        return TAG_UNDEFINED;
    }
}

// ---------------------------------------------------------------------------
// Top-level message
// ---------------------------------------------------------------------------

RefCollection *deploii_decode_message(const uint8_t *data, size_t size)
{
    // Same as the Arduino library's _decodeDataCallback(): the map is read in order as
    //   key1, moduleId, key2, data, key3, cardId, key4, type, key5, protocol
    // (MSGPACK_DEFINE_MAP), so fields are taken by position and key names aren't checked.
    // Keys must be strings, as in the Arduino msgStruct. Pairs after the fifth are skipped.
    MemReader reader = {data, size, 0};
    cmp_ctx_t ctx;
    cmp_init(&ctx, &reader, memRead, memSkip, NULL);

    uint32_t pairs;
    if (!cmp_read_map(&ctx, &pairs))
        return NULL;

    RefCollection *msg = Array_::mk();
    registerGCObj(msg); // keep alive while the field values are allocated
    for (int i = 0; i < DEPLOII_MSG_FIELD_COUNT; i++)
        Array_::push(msg, TAG_UNDEFINED);

    bool ok = true;
    for (uint32_t i = 0; i < pairs && ok; i++)
    {
        // keyN: read and ignored
        uint32_t keyLen;
        if (!cmp_read_str_size(&ctx, &keyLen) || !memSkip(&ctx, keyLen))
        {
            ok = false;
            break;
        }

        TValue value = decodeValue(&ctx, 0, &ok);
        if (ok && i < DEPLOII_MSG_FIELD_COUNT)
            Array_::setAt(msg, (int)i, value);
    }

    unregisterGCObj(msg);
    return ok ? msg : NULL;
}
