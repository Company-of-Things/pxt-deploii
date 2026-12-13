/**
 * Deploii: connect your micro:bit to deploii.no over Bluetooth Low Energy.
 *
 * The micro:bit speaks the same BLE protocol as the Deploii Arduino library
 * (Arduino UNO R4 handler): one primary service whose 16-bit UUID is a hash
 * of the board ID, with a "send" (0x4C1D) and a "receive" (0xA7F3)
 * characteristic.
 */
//% color="#2b6cb0" weight=95 icon="" block="Deploii"
namespace deploii {

    /**
     * Create the Deploii Bluetooth service for this board and start advertising.
     * Returns 0 on success, or a negative error code (see deploii_config.h):
     * -1 Bluetooth unavailable, -2 already connected, -3 invalid board ID,
     * -4 service add failed, -5 characteristic add failed,
     * -6 advertising data encode failed, -7 advertising configure failed,
     * -8 advertising start failed.
     * @param boardID the board ID from deploii.no
     */
    //% blockId=deploii_connect
    //% block="connect to Deploii with board ID $boardID"
    //% boardID.defl="board-id"
    //% weight=100
    export function connect(boardID: string): void {
        connect_dbg(boardID);
    }

    //% blockHidden=1
    //% shim=deploii::connect
    export function connect_dbg(boardID: string): number{
        // Simulator only: the simulator has no Bluetooth, so pretend it worked.
        // On hardware the C++ implementation in deploii.cpp runs instead.
        return 0;
    }

    /**
     * Send a value to a Deploii datastream.
     * The value can be a number, text, true/false, or a list of these (lists can be nested).
     * Returns 0 on success, or a negative error code:
     * -9 Deploii is not connected (or not subscribed yet),
     * -10 message too large, -11 sending failed, -12 lists nested too deep.
     * @param id the datastream ID from deploii.no
     * @param value the value to send
     */
    //% blockId=deploii_send
    //% block="send to Deploii datastream $id value $value"
    //% id.defl="datastream-id"
    //% value.shadow=math_number
    //% weight=90
    export function send(id: string, value: any): void {
        send_dbg(id, value);
    }

    //% blockHidden=1
    //% shim=deploii::send
    export function send_dbg(id: string, value: any): number {
        // Simulator only: nothing is sent.
        // On hardware deploii.cpp encodes the value as MessagePack and sends it.
        return 0;
    }

    // Simulator only: the handler passed to receive()
    let simReceiveHandler: (moduleId: string, data: string) => void = undefined;

    /**
     * Run code when Deploii sends data to this board.
     * Same as the Arduino library's receive(): only messages of type "module_data" are
     * passed on, as (moduleId, data), and data is text. Numbers and other values are
     * converted to text; use "parse to number" to get a number back.
     * Calling it again replaces the previous handler.
     * @param handler code to run, with the module ID and the data
     */
    //% blockId=deploii_on_receive
    //% block="on Deploii data received $moduleId $data"
    //% draggableParameters="reporter"
    //% shim=deploii::receive
    //% weight=80
    export function receive(handler: (moduleId: string, data: string) => void): void {
        // Simulator only: nothing is ever received, the handler is just stored.
        // On hardware deploii.cpp decodes each message and calls the handler.
        //
        // Two MakeCode rules apply here:
        // - The body must not be empty. A shim with an empty body gets no simulator fallback,
        //   and the simulator crashes looking for a native deploii.receive.
        // - Draggable block parameters can't be `any`: MakeCode's toolbox crashes rendering them.
        //   That's why data is a string (as in the Arduino library).
        simReceiveHandler = handler;
    }

    /**
     * Send an already encoded message (MessagePack bytes) to Deploii.
     * Advanced: prefer send.
     */
    //% shim=deploii::sendRaw
    //% blockHidden=1
    export function sendRaw(data: Buffer): number {
        // Simulator only
        return 0;
    }
}
