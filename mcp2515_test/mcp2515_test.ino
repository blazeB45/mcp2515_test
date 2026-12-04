/*
  MCP2515 test for ESP32-C3 (SPI check, loopback, listen-only, bitrate scan)
  Board:   ESP32-C3 SuperMini
  Library: autowp/arduino-mcp2515
  Serial:  115200 baud (set "USB CDC On Boot" to Enabled for the SuperMini)

  The sketch never transmits on a real bus. The only frames it sends are
  loopback frames, which stay inside the MCP2515.

  Commands (send them from the Serial Monitor, line ending: Newline)
    h          help
    t          SPI test: reset the chip and switch it to configuration mode
    l          loopback test: send 10 frames to itself and read them back
    s          bitrate scan in listen-only mode (125, 250, 500, 1000 kbit/s)
    r          start / stop listen-only reception at the selected bitrate
    b125       select bitrate: b125, b250, b500 or b1000 (kbit/s)
    c8 / c16   select the module crystal: 8 or 16 MHz
*/
#include <SPI.h>
#include <mcp2515.h>

// ---------------- Pins ----------------
const int PIN_SCK = 4, PIN_MISO = 5, PIN_MOSI = 6, PIN_CS = 7;

// ---------------- Settings ----------------
const uint32_t SCAN_MS   = 3000;   // listening time per bitrate during the scan
const uint32_t REPORT_MS = 5000;   // summary interval in listen-only mode

MCP2515 mcp(PIN_CS);

CAN_CLOCK clockSel = MCP_8MHZ;     // crystal on the module (check the marking on it)
CAN_SPEED speedSel = CAN_125KBPS;
bool listening = false;
uint32_t frameCount = 0;
uint32_t lastReport = 0;

const char* speedName(CAN_SPEED s) {
  switch (s) {
    case CAN_125KBPS:  return "125 kbit/s";
    case CAN_250KBPS:  return "250 kbit/s";
    case CAN_500KBPS:  return "500 kbit/s";
    case CAN_1000KBPS: return "1000 kbit/s";
    default:           return "other";
  }
}

void printHelp() {
  Serial.println();
  Serial.println("Commands: h help | t SPI test | l loopback | s bitrate scan | r listen on/off");
  Serial.println("          b125 b250 b500 b1000 select bitrate | c8 c16 select crystal (MHz)");
  Serial.printf("Selected: %s, %d MHz crystal\n", speedName(speedSel), clockSel == MCP_8MHZ ? 8 : 16);
}

// Reset the chip and apply the selected bitrate. Leaves it in configuration mode.
bool configureChip() {
  mcp.reset();
  delay(10);
  return mcp.setBitrate(speedSel, clockSel) == MCP2515::ERROR_OK;
}

// ---------------- Test 1: SPI ----------------
// setConfigMode() writes the mode request and then reads the status register back.
// It only succeeds if the chip answers correctly over SPI.
void spiTest() {
  Serial.println("SPI test: reset, then switch to configuration mode...");
  mcp.reset();
  delay(10);
  if (mcp.setConfigMode() == MCP2515::ERROR_OK) {
    Serial.println("PASS: the MCP2515 answers over SPI.");
  } else {
    Serial.println("FAIL: no valid answer from the MCP2515. Check:");
    Serial.println("  - 5 V and GND on the module (common GND with the ESP32)");
    Serial.println("  - SCK, MISO, MOSI and CS wires, and the pins in this sketch");
    Serial.println("  - the divider on MISO (5 V module to 3.3 V ESP32)");
    Serial.println("  - a loose or wrong SPI pin definition in SPI.begin()");
  }
}

// ---------------- Test 2: loopback ----------------
// In loopback mode the chip receives its own frames internally. The transceiver
// and the bus are NOT involved, so this tests the CAN controller and the SPI link only.
void loopbackTest() {
  Serial.println("Loopback test: 10 frames sent to itself...");
  if (!configureChip()) {
    Serial.println("FAIL: could not set the bitrate (SPI problem, see the SPI test).");
    return;
  }
  if (mcp.setLoopbackMode() != MCP2515::ERROR_OK) {
    Serial.println("FAIL: could not enter loopback mode.");
    return;
  }

  const int N = 10;
  int passed = 0;
  for (int i = 0; i < N; i++) {
    can_frame tx = {};
    tx.can_id  = 0x100 + i;
    tx.can_dlc = 8;
    for (int b = 0; b < 8; b++) tx.data[b] = (uint8_t)(i * 16 + b);

    if (mcp.sendMessage(&tx) != MCP2515::ERROR_OK) continue;

    can_frame rx;
    uint32_t t0 = millis();
    while (millis() - t0 < 100) {
      if (mcp.readMessage(&rx) == MCP2515::ERROR_OK) {
        if (rx.can_id == tx.can_id && rx.can_dlc == tx.can_dlc &&
            memcmp(rx.data, tx.data, 8) == 0) passed++;
        break;
      }
    }
  }

  Serial.printf("%d of %d frames came back unchanged.\n", passed, N);
  if (passed == N) {
    Serial.println("PASS: the CAN controller works. The transceiver and the bus are not tested by this mode.");
  } else {
    Serial.println("FAIL: check the crystal setting (c8 / c16) and the SPI wiring.");
  }
  mcp.setConfigMode();
}

// ---------------- Test 3: listen-only ----------------
void printFrame(const can_frame &rx) {
  bool ext = rx.can_id & CAN_EFF_FLAG;
  if (ext) Serial.printf("RX id=0x%08lX (ext) dlc=%d data=", (unsigned long)(rx.can_id & CAN_EFF_MASK), rx.can_dlc);
  else     Serial.printf("RX id=0x%03lX (std) dlc=%d data=", (unsigned long)(rx.can_id & CAN_SFF_MASK), rx.can_dlc);
  for (int i = 0; i < rx.can_dlc; i++) Serial.printf("%02X ", rx.data[i]);
  Serial.println();
}

bool startListening() {
  if (!configureChip()) {
    Serial.println("FAIL: could not set the bitrate (SPI problem, see the SPI test).");
    return false;
  }
  if (mcp.setListenOnlyMode() != MCP2515::ERROR_OK) {
    Serial.println("FAIL: could not enter listen-only mode.");
    return false;
  }
  frameCount = 0;
  lastReport = millis();
  return true;
}

void listenLoop() {
  can_frame rx;
  while (mcp.readMessage(&rx) == MCP2515::ERROR_OK) {
    frameCount++;
    printFrame(rx);
  }
  if (millis() - lastReport >= REPORT_MS) {
    lastReport = millis();
    uint8_t flags = mcp.getErrorFlags();
    Serial.printf("[%s] frames so far: %lu, RX error counter: %u, error flags: 0x%02X\n",
                  speedName(speedSel), (unsigned long)frameCount, mcp.errorCountRX(), flags);
    if (flags & (MCP2515::EFLG_RX0OVR | MCP2515::EFLG_RX1OVR)) mcp.clearRXnOVR();
    mcp.clearERRIF();
  }
}

void stopListening() {
  mcp.setConfigMode();
  Serial.printf("Listen-only stopped. %lu frames received.\n", (unsigned long)frameCount);
}

// Listen at each bitrate in turn. The right one gives valid frames and a low
// RX error counter; a wrong one gives no valid frames and a rising counter.
void scanBitrates() {
  const CAN_SPEED speeds[] = { CAN_125KBPS, CAN_250KBPS, CAN_500KBPS, CAN_1000KBPS };
  const int n = sizeof(speeds) / sizeof(speeds[0]);
  uint32_t best = 0;
  int bestIdx = -1;

  Serial.printf("Scan in listen-only mode, %lu s per bitrate, %d MHz crystal...\n",
                (unsigned long)(SCAN_MS / 1000), clockSel == MCP_8MHZ ? 8 : 16);

  for (int i = 0; i < n; i++) {
    speedSel = speeds[i];
    if (!startListening()) return;

    uint32_t frames = 0;
    uint8_t maxRec = 0;
    uint32_t t0 = millis();
    while (millis() - t0 < SCAN_MS) {
      can_frame rx;
      if (mcp.readMessage(&rx) == MCP2515::ERROR_OK) frames++;
      uint8_t rec = mcp.errorCountRX();
      if (rec > maxRec) maxRec = rec;
    }
    Serial.printf("  %s: %lu frames, highest RX error counter %u\n",
                  speedName(speedSel), (unsigned long)frames, maxRec);
    if (frames > best) { best = frames; bestIdx = i; }
    mcp.setConfigMode();
  }

  if (bestIdx >= 0) {
    speedSel = speeds[bestIdx];
    Serial.printf("Most likely bitrate: %s (selected). Use r to listen at it.\n", speedName(speedSel));
  } else {
    Serial.println("No valid frame at any bitrate. Check CANH / CANL, the signal ground, the transceiver, and whether the bus is active.");
  }
}

// ---------------- Commands ----------------
void handleCommand(String s) {
  s.trim();
  if (s.length() == 0) return;
  char c = tolower(s[0]);

  if (listening && c != 'r') {
    Serial.println("Stop listening first (send r).");
    return;
  }

  if (c == 'h') printHelp();
  else if (c == 't') spiTest();
  else if (c == 'l') loopbackTest();
  else if (c == 's') scanBitrates();
  else if (c == 'r') {
    if (listening) { listening = false; stopListening(); }
    else if (startListening()) {
      listening = true;
      Serial.printf("Listen-only at %s. Nothing is transmitted. Send r to stop.\n", speedName(speedSel));
    }
  }
  else if (c == 'b') {
    int v = s.substring(1).toInt();
    if      (v == 125)  speedSel = CAN_125KBPS;
    else if (v == 250)  speedSel = CAN_250KBPS;
    else if (v == 500)  speedSel = CAN_500KBPS;
    else if (v == 1000) speedSel = CAN_1000KBPS;
    else { Serial.println("Use b125, b250, b500 or b1000."); return; }
    printHelp();
  }
  else if (c == 'c') {
    int v = s.substring(1).toInt();
    if      (v == 8)  clockSel = MCP_8MHZ;
    else if (v == 16) clockSel = MCP_16MHZ;
    else { Serial.println("Use c8 or c16."); return; }
    printHelp();
  }
  else Serial.println("Unknown command. Send h for help.");
}

void setup() {
  Serial.begin(115200);
  delay(2000);                       // USB CDC: wait for the serial monitor
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_CS);
  printHelp();
  spiTest();
}

void loop() {
  if (Serial.available()) handleCommand(Serial.readStringUntil('\n'));
  if (listening) listenLoop();
}
