# MCP2515 test for ESP32-C3

> **Full write-up:** [Testing an MCP2515 CAN module with an ESP32-C3: SPI check, loopback and listen-only](https://esp32-lab.techmediaconsulting.com/projects/mcp2515-esp32-c3-test/) on ESP32 Lab: what each test proves and how to read the results.

A small Arduino sketch to test an MCP2515 CAN module on an ESP32-C3 before connecting it to a real bus: an SPI check, a loopback test, listen-only reception and a bitrate scan. It never transmits on a real bus; the only frames it sends are loopback frames, which stay inside the MCP2515.

## Tests

| Command | Test | What it proves |
|---|---|---|
| `t` | SPI test | The chip answers over SPI (wiring, power, MISO level) |
| `l` | Loopback | The CAN controller and the crystal setting work. The transceiver and the bus are not involved |
| `s` | Bitrate scan | Listens at 125, 250, 500 and 1000 kbit/s and reports frames and the RX error counter for each |
| `r` | Listen-only | Prints every frame on the bus without acknowledging or transmitting |
| `b125` `b250` `b500` `b1000` | Select bitrate | |
| `c8` `c16` | Select crystal | 8 or 16 MHz, as marked on the module |
| `h` | Help | |

Send commands from the Serial Monitor (115200 baud, line ending: Newline).

## Wiring

| Function | GPIO |
|---|---|
| MCP2515 SCK / MISO / MOSI / CS | 4 / 5 / 6 / 7 |

The INT pin is not used. A 5 V module needs a divider on MISO for the 3.3 V ESP32 (for example 1.8 kohm in series and 3 kohm to ground, about 3.1 V).

## Build

Arduino IDE with the ESP32 board package (`ESP32C3 Dev Module`, USB CDC On Boot: Enabled) and the `autowp/arduino-mcp2515` library. Open `mcp2515_test/mcp2515_test.ino` and upload.

## Notes

- Listen-only mode does not acknowledge frames. On a bus with a single transmitter, that transmitter may count acknowledgement errors, but you can still read its frames. For normal operation use normal mode.
- The bitrate scan is the quickest way to find the speed of an unknown bus: the right bitrate gives valid frames and a low RX error counter, a wrong one gives none.

## License

MIT, see the LICENSE file.

## More from ESP32 Lab

- [ESP32-C3 and SN65HVD230 CAN module: why the Huawei R4850G2 did not answer, and how to test your module](https://esp32-lab.techmediaconsulting.com/projects/esp32-c3-sn65hvd230-can-test/)
- [Control an Emerson R48-2000eR rectifier over CAN with an ESP32-C3 and MCP2515 to charge a LiFePO4 battery](https://esp32-lab.techmediaconsulting.com/projects/r48-2000e-can-charger/)

All projects: <https://esp32-lab.techmediaconsulting.com/>