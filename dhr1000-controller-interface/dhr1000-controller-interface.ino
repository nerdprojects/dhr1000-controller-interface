#include <SPI.h>

/*
 *** WIRING ***
 * 
 * DHR-1000      Arduino Uno
 * CN502
 * 
 * 1 SCK ------- D13
 * 2 SI -------- D11
 * 3 CS -------- D10
 * 4 SO -------- D12
 * 5 RESET ----- D8
 * 6 5V -------- 5V
 * 7 GND ------- GND
 * 8 GND ------- GND
 * 
 * (note that SI and SO is incorrectly referenced in the service manual, it is switched)
 * 
 * 
 *** SERIAL INTERFACE (115200 baud) ***
 *
 * KEY AND KNOB CHANGES (Arduino sends) 
 * 
 * KEYNAME [DOWN|UP]
 * e.g. "PLAYER DOWN", "PLAYER UP"
 *
 * TURNING KNOBS [0-255]
 * e.g. "REC_LEVEL 127"
 * 
 * DIRECTIONAL KNOBS [-5|-4|-3|-2|-1|0|+1|+2|+3|+4|+5]
 * e.g. "JOG +3", "JOG -1", "JOG 0", "SHUTTLE +5"
 * 
 * SLIDE SWITCHES [0-6]
 * e.g. "COMMAND MODE 0", "MONITOR 1"
 * 
 * (note that the two command mode switches are logically combined to one command mode value by the uC)
 *
 *
 * LED SERIAL COMMAND (Arduino receives)
 *
 * LEDNAME [ON|OFF]
 * e.g. "JOG_PLAY ON", "VIDEO OFF"
 *
 * (note there is no LED under the JOG_STOP button)
 * 
 *
 *** SPI ***
 * 
 * Command / responses are always 8 bytes. SPI mode 3.
 * 500'000 HZ, but slower and higher might also work.
 * 
 * REQUEST MESSAGE FORMAT
 * 
 * | controls leds (bit based)
 * |
 * |     | controls leds (bit based)
 * |     |
 * |     |     | not used
 * |     |     |
 * |     |     |     | not used
 * |     |     |     |
 * FF FF FF 00 00 00 00 F0
 *    |     |     |     | checksum
 *    |     |     |
 *    |     |     | not used
 *    |     |
 *    |     | not used
 *    |
 *    | controls leds (bit based)
 *
 *
 * RESPONSE MESSAGE FORMAT
 * 
 * | pressed key (every key has its own number, 255 = no key pressed)
 * |
 * |     | rec balance knob value (0-255)
 * |     |
 * |     |     | jog (left nibble = direction [0|8], right nibble = value [0-3])
 * |     |     |
 * |     |     |     | slide switches (0-6)
 * |     |     |     |
 * FF 7E 7C 82 80 00 A0 50
 *    |     |     |     | checksum
 *    |     |     |
 *    |     |     | shuttle (left nibble = direction [0|8], right nibble = value [0-5])
 *    |     |
 *    |     | audio mix balance knob value (0-255)
 *    |
 *    | rec level knob value (0-255)
 *    
 */

const uint8_t sckPin = 13;
const uint8_t siPin = 11;
const uint8_t csPin = 10;
const uint8_t soPin = 12;
const uint8_t resetPin = 8;

char ledCommandBuffer[16];
uint8_t ledCommandBufferPointer = 0;
 
uint8_t spiCommand[8] = {0};
uint8_t spiResponse[8] = {0};
uint8_t spiLastResponse[8] = {0};
SPISettings settings(500000, LSBFIRST, SPI_MODE3); 

const uint8_t pollIntervalMillis = 10;
uint32_t lastPollMillis = 0;

bool startupReportDone = false;

const char* const keys[0x100] = {
  "JOG_STOP",       // 0x00
  "JOG_PLAY",       // 0x01
  "PAUSE",          // 0x02
  "STOP",           // 0x03
  "JOG_PAUSE",      // 0x04
  "FF",             // 0x05
  "REW",            // 0x06
  "PLAY",           // 0x07
  "REC",            // 0x08
  nullptr,          // 0x09
  nullptr,          // 0x0A
  "INPUT_SELECT",   // 0x0B
  "TV_VTR",         // 0x0C
  "MAIN_SUB",       // 0x0D
  nullptr,          // 0x0E
  "DISPLAY",        // 0x0F
  "COUNTER_SELECT", // 0x10
  "COUNTER_RESET",  // 0x11
  nullptr,          // 0x12
  nullptr,          // 0x13
  nullptr,          // 0x14
  nullptr,          // 0x15
  "SEARCH_SELECT",  // 0x16
  "PREV_INDEX",     // 0x17
  "NEXT_INDEX",     // 0x18
  "MENU",           // 0x19
  "CURSOR_UP",      // 0x1A
  "CURSOR_DOWN",    // 0x1B
  "CURSOR_LEFT",    // 0x1C
  "CURSOR_RIGHT",   // 0x1D
  "EXECUTE",        // 0x1E
  nullptr,          // 0x1F
  "INSERT_VIDEO",   // 0x20
  "INSERT_STEREO1", // 0x21
  "INSERT_STEREO2", // 0x22
  "DUPLICATE",      // 0x23
  "EDIT_STANDBY",   // 0x24
  "ASSEMBLE",       // 0x25
  "START_PAUSE",    // 0x26
  "EVENT_BACK",     // 0x27
  "EVENT_FWD",      // 0x28
  "MARK",           // 0x29
  "PLAYER",         // 0x2A
  "RECORDER",       // 0x2B
  "QUICK_TIMER",    // 0x2C
  "VPS_PDC",        // 0x2D
  "PROGRAM_PLUS",   // 0x2E
  "PROGRAM_MINUS",  // 0x2F
  "OPEN_CLOSE",     // 0x30
  nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x31 - 0x38
  nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x39 - 0x40
  nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x41 - 0x48
  nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x49 - 0x50
  nullptr,          // 0x51
  "EASY_SET_UP",    // 0x52
  "RF_CH_SET",      // 0x53
};

const char* const leds[0x23] = {
  "ASSEMBLE",       // 0x00
  "EDIT",           // 0x01
  "DUPLICATE",      // 0x02
  "VIDEO",          // 0x03
  "STEREO1",        // 0x04
  "STEREO2",        // 0x05
  nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x06 - 0x0D
  nullptr, nullptr, // 0x0E - 0x0F
  "16BIT",          // 0x10
  "12BIT",          // 0x11
  "ST1",            // 0x12
  "ST2",            // 0x13
  "RECORDER",       // 0x14
  "PLAYER",         // 0x15
  "JOG_PLAY",       // 0x16
  "JOG_PAUSE",      // 0x17
  nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, // 0x18 - 0x1F
  "INDEX",          // 0x20
  "DATE",           // 0x21
  "PHOTO",          // 0x22
};

void serialPrintBuffer(const uint8_t (&buffer)[8]) {
  for (int i = 0; i < 8; i++) {
    if (buffer[i] < 0x10) {
      Serial.print("0");
    }
    Serial.print(buffer[i], HEX);
    Serial.print(" ");
  }
  Serial.println();
}

void invokeLedCommand() {

  char* ledName  = strtok(ledCommandBuffer, " ");
  char* ledState = strtok(nullptr, " ");

  if (ledName == nullptr || ledState == nullptr) {
    return;
  }

  bool ledOn = false;
  if (strcasecmp(ledState, "ON") == 0) {
    ledOn = true;
  }
  
  for (uint8_t i = 0; i < 0x23; i++) {
    if (leds[i] == nullptr) {
      continue;
    }
    if (strcasecmp(leds[i], ledName) == 0) {

      // byte offset is left nibble
      const uint8_t ledByteOffset = i >> 4;
      // bit offset is right nibble
      const uint8_t ledBitOffset = i & 0xf;
      uint8_t ledBitMask = 1 << ledBitOffset;

      if (ledOn) {
        spiCommand[ledByteOffset] |= ledBitMask;
      } else {
        ledBitMask = ~ledBitMask;
        spiCommand[ledByteOffset] &= ledBitMask;
      }
      return;
    }
  }
}

void doSpiTransaction() { 
  SPI.beginTransaction(settings);
  digitalWrite (csPin, LOW);
  
  for (int i = 0; i < 8; i++) {
    spiResponse[i] = SPI.transfer(spiCommand[i]);
  }
  
  digitalWrite (csPin, HIGH);
  SPI.endTransaction();
}

uint8_t calculateChecksum(uint8_t command[]) {
  uint8_t checksum = 0xf;
  for (uint8_t i = 0; i < 7; i++) {
    checksum ^= command[i];
  }
  return checksum;
}

void evaluateKeys() {
  const uint8_t lastKey = spiLastResponse[0];
  const uint8_t currentKey = spiResponse[0];

  if (lastKey == currentKey) {
    return;
  }

  if (currentKey == 0xff) {
    const char* releasedKeyName = keys[lastKey];
    if (releasedKeyName == nullptr) {
      Serial.println("ERROR: UNEXPECTED RELEASED KEY");
      return;
    }
    Serial.print(releasedKeyName);
    Serial.println(" UP");
  } else {
    const char* pressedKeyName = keys[currentKey];
    if (pressedKeyName == nullptr) {
      Serial.println("ERROR: UNEXPECTED PRESSED KEY");
      return;
    }
    Serial.print(pressedKeyName);
    Serial.println(" DOWN");
  }
}

void evaluateKnob(const char* knobName, const uint8_t knobByte, const bool directional = false) {
  const uint8_t lastValue = spiLastResponse[knobByte];
  uint8_t currentValue = spiResponse[knobByte];

  if (lastValue == currentValue) {
    return;
  }

  Serial.print(knobName);
  Serial.print(" ");

  if (directional) {
    char direction = '+';
    // bit 7 is direction
    if ((currentValue & 0x80) == 0x80) {
      direction = '-';
    }
    // bit 0 - 6 is value
    currentValue &= 0x7F;

    if (currentValue > 0) {
      Serial.print(direction);
    }
  }
  
  Serial.println(currentValue);
}

void evaluateTurningKnobs() {
  evaluateKnob("REC_LEVEL", 1);
  evaluateKnob("REC_BALANCE", 2);
  evaluateKnob("MIX_BALANCE", 3);
}

void evaluateJogAndShuttle() {
  evaluateKnob("JOG", 4, true);
  evaluateKnob("SHUTTLE", 5, true);
}

void evaluateSlideSwitches() {
  // bit 0 - 2 is command mode, it is controlled by two sliders
  const uint8_t lastCommandModeValue = spiLastResponse[6] & 0x7;
  const uint8_t currentCommandModeValue = spiResponse[6] & 0x7;

  // bit 3-4 is audio monitor
  const uint8_t lastAudioMonitorValue = (spiLastResponse[6] & 0x18) >> 3;
  const uint8_t currentAudioMonitorValue = (spiResponse[6] & 0x18) >> 3;

  if (lastCommandModeValue != currentCommandModeValue) {
    Serial.print("COMMAND_MODE ");
    Serial.println(currentCommandModeValue);
  }

  if (lastAudioMonitorValue != currentAudioMonitorValue) {
    Serial.print("MONITOR ");
    Serial.println(currentAudioMonitorValue);
  }
}

void setup() {
  pinMode(csPin, OUTPUT);
  digitalWrite(csPin, HIGH);
  pinMode(resetPin, OUTPUT);
  digitalWrite(resetPin, HIGH);
  SPI.begin();
  Serial.begin(115200);
}

void loop() {
  uint32_t currentMillis = millis();
  if (currentMillis - lastPollMillis > pollIntervalMillis) {
    spiCommand[7] = calculateChecksum(spiCommand);
    doSpiTransaction();
    //serialPrintBuffer(spiResponse);

    if (calculateChecksum(spiResponse) == spiResponse[7]) {

      if (startupReportDone == false) {
        spiLastResponse[0] = spiResponse[0];
        spiLastResponse[1] = ~spiResponse[1];
        spiLastResponse[2] = ~spiResponse[2];
        spiLastResponse[3] = ~spiResponse[3];
        spiLastResponse[4] = ~spiResponse[4];
        spiLastResponse[5] = ~spiResponse[5];
        spiLastResponse[6] = ~spiResponse[6];
        startupReportDone = true;
      }
      
      evaluateKeys();
      evaluateTurningKnobs();
      evaluateJogAndShuttle();
      evaluateSlideSwitches();
      memcpy(spiLastResponse, spiResponse, 8);
    }
    
    lastPollMillis = currentMillis;
  }

  while (Serial.available() > 0) {
    char serialChar = Serial.read();
    if (serialChar == '\r') {
      continue;
    } else if (serialChar == '\n') {
      ledCommandBuffer[ledCommandBufferPointer] = '\0';
      invokeLedCommand();
      ledCommandBufferPointer = 0;
    } else if (ledCommandBufferPointer < 15) {
      ledCommandBuffer[ledCommandBufferPointer] = serialChar;
      ledCommandBufferPointer += 1;
    }
  }
}
