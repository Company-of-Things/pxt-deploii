#include "pxt.h"
#include "deploii_config.h"
#include "deploii_hash.h"
#include "deploii_service.h"
#include "deploii_msgpack.h"
#include <stdlib.h>

using namespace pxt;

namespace deploii {

#if DEPLOII_HAS_BLE
static DeploiiService *service = NULL;
static void decodeDataCallback(const uint8_t *data, size_t size);
static void fieldToString(RefCollection *msg, int index);
#endif

// The user's receive handler, like _receiveCallback in the Arduino library
static Action receiveCallback = NULL;

/*
 * C++ side of deploii.connect() in main.ts.
 * Hashes the board ID into the service UUID, creates the Deploii service and starts advertising.
 * Returns DEPLOII_OK (0) or a negative DEPLOII_ERR_* code from deploii_config.h.
 *
 * (A //% line with no doc comment exports the function without adding it to shims.d.ts,
 * because main.ts already declares it.)
 */
//%
int connect(String boardID) {
#if DEPLOII_HAS_BLE
    if (service != NULL && service->isAdvertising())
        return DEPLOII_ERR_ALREADY_CONNECTED;

    if (!(uBit.bleManager.status & DEVICE_COMPONENT_RUNNING))
        return DEPLOII_ERR_BLE_UNAVAILABLE;

    if (boardID == NULL || boardID->getUTF8Size() == 0)
        return DEPLOII_ERR_INVALID_BOARD_ID;

    uint16_t uuid = deploii_hash(boardID->getUTF8Data(), boardID->getUTF8Size());
    DEPLOII_LOG("[deploii] board ID \"%s\" -> UUID 0x%04x\r\n", boardID->getUTF8Data(), (unsigned int)uuid);

    // A service cannot be removed from the GATT table, so it is created once and
    // reused if connect() is called again after a failure.
    if (service == NULL)
        service = new DeploiiService();
    else if (service->isReady() && service->uuid() != uuid)
        return DEPLOII_ERR_ALREADY_CONNECTED;

    int result = service->begin(uuid);
    if (result != DEPLOII_OK)
        return result;

    // receive() may have been called before connect()
    if (receiveCallback != NULL)
        service->setDataCallback(decodeDataCallback);

    return service->startAdvertising();
#else
    (void)boardID;
    return DEPLOII_ERR_BLE_UNAVAILABLE;
#endif
}

/*
 * C++ side of deploii.send() in main.ts.
 * Encodes { "<id>": value } as MessagePack (deploii_msgpack.cpp) and sends it
 * using the Arduino packet format.
 * Returns DEPLOII_OK (0) or a negative DEPLOII_ERR_* code.
 */
//%
int send(String id, TValue value) {
#if DEPLOII_HAS_BLE
    if (service == NULL || !service->isReady())
        return DEPLOII_ERR_NOT_CONNECTED;

    uint8_t *data;
    size_t size;
    int result = deploii_encode_message(id, value, &data, &size);
    if (result != DEPLOII_OK)
        return result;

    result = service->send(data, size);
    free(data);
    return result;
#else
    (void)id;
    (void)value;
    return DEPLOII_ERR_BLE_UNAVAILABLE;
#endif
}

/*
 * C++ side of deploii.sendRaw() in main.ts.
 * Sends an already encoded message using the Arduino packet format.
 * Returns DEPLOII_OK (0) or a negative DEPLOII_ERR_* code.
 */
//%
int sendRaw(Buffer data) {
#if DEPLOII_HAS_BLE
    if (service == NULL || !service->isReady())
        return DEPLOII_ERR_NOT_CONNECTED;
    if (data == NULL)
        return DEPLOII_OK;
    return service->send(data->data, data->length);
#else
    (void)data;
    return DEPLOII_ERR_BLE_UNAVAILABLE;
#endif
}

/*
 * C++ side of deploii.receive() in main.ts. Same as Deploii::receive() in the Arduino library:
 * stores the user's callback and gives the service the decoder as its data callback.
 * Calling it again replaces the callback.
 */
//%
void receive(Action cb) {
    if (cb == receiveCallback)
        return;
    // Keep the callback alive for the garbage collector while it's stored here
    if (cb != NULL) {
        incr(cb);
        registerGCPtr((TValue)cb);
    }
    if (receiveCallback != NULL) {
        unregisterGCPtr((TValue)receiveCallback);
        decr(receiveCallback);
    }
    receiveCallback = cb;

#if DEPLOII_HAS_BLE
    if (service != NULL)
        service->setDataCallback(decodeDataCallback);
#endif
}

#if DEPLOII_HAS_BLE
/*
 * Same as _decodeDataCallback() in the Arduino library: decode the message, ignore anything
 * that isn't "module_data", and call the user's callback with (moduleId, data).
 * Runs in a fiber (see DeploiiService::receiveCharacteristicWrittenCallback()).
 */
static void decodeDataCallback(const uint8_t *data, size_t size) {
    Action cb = receiveCallback;
    if (cb == NULL)
        return;

    RefCollection *msg = deploii_decode_message(data, size);
    if (msg == NULL) {
        DEPLOII_LOG("[deploii] could not decode a %d byte message\r\n", (int)size);
        return;
    }
    registerGCObj(msg); // keep moduleId and data alive while the callback runs

    TValue type = msg->getAt(DEPLOII_MSG_TYPE);
    static const char moduleData[] = "module_data";
    bool isModuleData = type != NULL && valType(type) == ValType::String &&
                        ((String)type)->getUTF8Size() == sizeof(moduleData) - 1 &&
                        memcmp(((String)type)->getUTF8Data(), moduleData, sizeof(moduleData) - 1) == 0;

    if (isModuleData) {
        // The handler takes (moduleId: string, data: string), like the Arduino's
        // (String ID, String data). Convert in place so msg keeps the new strings alive.
        fieldToString(msg, DEPLOII_MSG_MODULE_ID);
        fieldToString(msg, DEPLOII_MSG_DATA);
        runAction2(cb, msg->getAt(DEPLOII_MSG_MODULE_ID), msg->getAt(DEPLOII_MSG_DATA));
    }

    unregisterGCObj(msg);
}

/*
 * Replace a decoded field with its text form: strings stay as they are, a missing field
 * or nil becomes "" (an empty Arduino String), anything else uses the same conversion as
 * joining it to text in TypeScript (numbers -> "42" / "1.5", booleans -> "true").
 */
static void fieldToString(RefCollection *msg, int index) {
    TValue v = msg->getAt(index);
    if (valType(v) == ValType::String)
        return;
    String s = (v == TAG_UNDEFINED || v == TAG_NULL) ? mkString("", 0) : numops::toString(v);
    Array_::setAt(msg, index, (TValue)s);
}
#endif

} // namespace deploii
