/*
  MIDI Footcontroller — Arduino Pro Micro / Leonardo (ATmega32U4)
  https://github.com/ShivamHimatsingka/MIDI_Footcontroller_Arduino_ProMicro

  8 momentary footswitches on pins D2–D9 (other leg to GND).
  Shows up as a class-compliant USB MIDI device.

  Every footswitch can be configured from the web configurator (docs/index.html,
  hosted on GitHub Pages) without re-uploading this sketch. The settings are sent
  over USB as SysEx and stored in EEPROM, so they survive unplugging.

  Footswitch modes:
    Off             — does nothing
    Program Change  — sends PC <number>
    Program Up/Down — steps to the next/previous program, wrapping within a range
    CC Momentary    — CC <number> = value A on press, value B on release
    CC Toggle       — CC <number> alternates between value A and value B on each press
    CC Trigger      — CC <number> = value A on press only
    Note Momentary  — note <number> (velocity A) held while the switch is held
    Note Toggle     — note <number> turns on with one press and off with the next

  Factory reset: hold footswitch 1 while plugging the board in.
*/

#include <MIDIUSB.h>
#include <EEPROM.h>

// ---------------------------------------------------------------------------
// Hardware
// ---------------------------------------------------------------------------
const uint8_t NUM_BUTTONS = 8;
const uint8_t BUTTON_PINS[NUM_BUTTONS] = {2, 3, 4, 5, 6, 7, 8, 9};

// ---------------------------------------------------------------------------
// Versions (sent to the configurator)
// ---------------------------------------------------------------------------
const uint8_t FW_VERSION_MAJOR = 2;
const uint8_t FW_VERSION_MINOR = 0;
const uint8_t CONFIG_LAYOUT_VERSION = 1;  // bump when the Config layout changes

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------
enum Mode : uint8_t {
  MODE_OFF = 0,
  MODE_PC = 1,
  MODE_PC_UP = 2,
  MODE_PC_DOWN = 3,
  MODE_CC_MOMENTARY = 4,
  MODE_CC_TOGGLE = 5,
  MODE_CC_TRIGGER = 6,
  MODE_NOTE_MOMENTARY = 7,
  MODE_NOTE_TOGGLE = 8,
  MODE_COUNT
};

// Every field is 0–127 so the whole struct can travel inside SysEx as-is.
struct ButtonConfig {
  uint8_t mode;     // Mode
  uint8_t channel;  // 0 = use global channel, 1–16 = this channel
  uint8_t number;   // PC number, CC number or note number
  uint8_t a;        // CC/velocity "on" value, or range start for Program Up/Down
  uint8_t b;        // CC "off" value, or range end for Program Up/Down
};

struct Config {
  uint8_t globalChannel;  // 1–16
  uint8_t debounceMs;     // 1–127
  ButtonConfig buttons[NUM_BUTTONS];
};

const uint8_t CONFIG_SIZE = sizeof(Config);  // 2 + 8 * 5 = 42 bytes

Config cfg;

// EEPROM layout: [magic][layout version][Config bytes...]
const uint8_t EEPROM_MAGIC = 0x46;  // 'F'
const int EEPROM_ADDR_MAGIC = 0;
const int EEPROM_ADDR_VERSION = 1;
const int EEPROM_ADDR_CONFIG = 2;

// ---------------------------------------------------------------------------
// SysEx protocol
//   F0 7D 46 43 <command> <data...> F7
//   7D = non-commercial / educational manufacturer ID, 46 43 = "FC"
// ---------------------------------------------------------------------------
const uint8_t SYSEX_ID[] = {0x7D, 0x46, 0x43};

// Host -> device
const uint8_t CMD_IDENTIFY = 0x01;       // -> REPLY_IDENTITY
const uint8_t CMD_GET_CONFIG = 0x02;     // -> REPLY_CONFIG
const uint8_t CMD_SET_CONFIG = 0x03;     // <42 bytes> -> saves, REPLY_CONFIG
const uint8_t CMD_FACTORY_RESET = 0x04;  // -> saves defaults, REPLY_CONFIG
const uint8_t CMD_MONITOR = 0x05;        // <0|1> footswitch events on/off (auto-off after 5 s)

// Device -> host
const uint8_t REPLY_IDENTITY = 0x41;  // <fw major> <fw minor> <num buttons> <layout version>
const uint8_t REPLY_CONFIG = 0x42;    // <42 bytes>
const uint8_t REPLY_EVENT = 0x50;     // <button index> <pressed 0|1> <toggled 0|1>
const uint8_t REPLY_ERROR = 0x7F;     // <command that failed>

const unsigned long MONITOR_TIMEOUT_MS = 5000;

// ---------------------------------------------------------------------------
// Runtime state
// ---------------------------------------------------------------------------
struct ButtonState {
  bool pressed;       // debounced state
  bool lastReading;   // raw state at last change
  unsigned long lastChange;
  bool toggled;       // for toggle modes
};

ButtonState state[NUM_BUTTONS];
uint8_t currentProgram[16];  // last program sent on each channel, for Program Up/Down
unsigned long monitorUntil = 0;
bool monitorOn = false;

uint8_t rxBuf[64];
uint8_t rxLen = 0;
bool rxInSysex = false;
bool rxOverflow = false;

// ---------------------------------------------------------------------------
// Config helpers
// ---------------------------------------------------------------------------
void setDefaults(Config &c) {
  // Same behaviour as the original sketch: footswitch N sends PC N-1 on channel 1.
  c.globalChannel = 1;
  c.debounceMs = 20;
  for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
    c.buttons[i].mode = MODE_PC;
    c.buttons[i].channel = 0;
    c.buttons[i].number = i;
    c.buttons[i].a = 127;
    c.buttons[i].b = 0;
  }
}

// Forces every field into its valid range.
void sanitize(Config &c) {
  if (c.globalChannel < 1 || c.globalChannel > 16) c.globalChannel = 1;
  if (c.debounceMs < 1) c.debounceMs = 1;
  if (c.debounceMs > 127) c.debounceMs = 127;
  for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
    ButtonConfig &b = c.buttons[i];
    if (b.mode >= MODE_COUNT) b.mode = MODE_OFF;
    if (b.channel > 16) b.channel = 0;
    b.number &= 0x7F;
    b.a &= 0x7F;
    b.b &= 0x7F;
  }
}

void loadConfig() {
  if (EEPROM.read(EEPROM_ADDR_MAGIC) == EEPROM_MAGIC &&
      EEPROM.read(EEPROM_ADDR_VERSION) == CONFIG_LAYOUT_VERSION) {
    uint8_t *p = (uint8_t *)&cfg;
    for (uint8_t i = 0; i < CONFIG_SIZE; i++) p[i] = EEPROM.read(EEPROM_ADDR_CONFIG + i);
    sanitize(cfg);
  } else {
    setDefaults(cfg);
  }
}

void saveConfig() {
  const uint8_t *p = (const uint8_t *)&cfg;
  for (uint8_t i = 0; i < CONFIG_SIZE; i++) EEPROM.update(EEPROM_ADDR_CONFIG + i, p[i]);
  EEPROM.update(EEPROM_ADDR_VERSION, CONFIG_LAYOUT_VERSION);
  EEPROM.update(EEPROM_ADDR_MAGIC, EEPROM_MAGIC);
}

uint8_t channelFor(const ButtonConfig &b) {
  return b.channel ? b.channel : cfg.globalChannel;
}

// ---------------------------------------------------------------------------
// MIDI out
// ---------------------------------------------------------------------------
void sendPacket(uint8_t cin, uint8_t b1, uint8_t b2, uint8_t b3) {
  midiEventPacket_t p = {cin, b1, b2, b3};
  MidiUSB.sendMIDI(p);
}

void sendProgramChange(uint8_t ch, uint8_t program) {
  sendPacket(0x0C, 0xC0 | (ch - 1), program, 0);
  currentProgram[ch - 1] = program;
}

void sendControlChange(uint8_t ch, uint8_t control, uint8_t value) {
  sendPacket(0x0B, 0xB0 | (ch - 1), control, value);
}

void sendNoteOn(uint8_t ch, uint8_t note, uint8_t velocity) {
  if (velocity == 0) velocity = 1;  // velocity 0 would mean note off
  sendPacket(0x09, 0x90 | (ch - 1), note, velocity);
}

void sendNoteOff(uint8_t ch, uint8_t note) {
  sendPacket(0x08, 0x80 | (ch - 1), note, 0);
}

// data must start with F0 and end with F7.
void sendSysex(const uint8_t *data, uint8_t len) {
  uint8_t i = 0;
  while (len - i > 3) {
    sendPacket(0x04, data[i], data[i + 1], data[i + 2]);  // SysEx start/continue
    i += 3;
  }
  uint8_t rest = len - i;  // 1–3 bytes, the last one is F7
  sendPacket(0x04 + rest, data[i], rest > 1 ? data[i + 1] : 0, rest > 2 ? data[i + 2] : 0);
  MidiUSB.flush();
}

void sendReply(uint8_t command, const uint8_t *data, uint8_t len) {
  uint8_t msg[6 + CONFIG_SIZE];
  uint8_t n = 0;
  msg[n++] = 0xF0;
  for (uint8_t i = 0; i < sizeof(SYSEX_ID); i++) msg[n++] = SYSEX_ID[i];
  msg[n++] = command;
  for (uint8_t i = 0; i < len && n < sizeof(msg) - 1; i++) msg[n++] = data[i] & 0x7F;
  msg[n++] = 0xF7;
  sendSysex(msg, n);
}

void sendConfigReply() {
  sendReply(REPLY_CONFIG, (const uint8_t *)&cfg, CONFIG_SIZE);
}

// ---------------------------------------------------------------------------
// Footswitch actions
// ---------------------------------------------------------------------------
void onPress(uint8_t i) {
  const ButtonConfig &b = cfg.buttons[i];
  ButtonState &s = state[i];
  uint8_t ch = channelFor(b);
  uint8_t lo = min(b.a, b.b);
  uint8_t hi = max(b.a, b.b);
  uint8_t cur = currentProgram[ch - 1];

  switch (b.mode) {
    case MODE_PC:
      sendProgramChange(ch, b.number);
      break;
    case MODE_PC_UP:
      sendProgramChange(ch, (cur < lo || cur >= hi) ? lo : cur + 1);
      break;
    case MODE_PC_DOWN:
      sendProgramChange(ch, (cur <= lo || cur > hi) ? hi : cur - 1);
      break;
    case MODE_CC_MOMENTARY:
    case MODE_CC_TRIGGER:
      sendControlChange(ch, b.number, b.a);
      break;
    case MODE_CC_TOGGLE:
      s.toggled = !s.toggled;
      sendControlChange(ch, b.number, s.toggled ? b.a : b.b);
      break;
    case MODE_NOTE_MOMENTARY:
      sendNoteOn(ch, b.number, b.a);
      break;
    case MODE_NOTE_TOGGLE:
      s.toggled = !s.toggled;
      if (s.toggled) sendNoteOn(ch, b.number, b.a);
      else sendNoteOff(ch, b.number);
      break;
    default:
      break;
  }
}

void onRelease(uint8_t i) {
  const ButtonConfig &b = cfg.buttons[i];
  uint8_t ch = channelFor(b);
  switch (b.mode) {
    case MODE_CC_MOMENTARY:
      sendControlChange(ch, b.number, b.b);
      break;
    case MODE_NOTE_MOMENTARY:
      sendNoteOff(ch, b.number);
      break;
    default:
      break;
  }
}

// Releases any notes that are still sounding, then clears toggle states.
// Called before a new config replaces the current one.
void releaseAll() {
  for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
    const ButtonConfig &b = cfg.buttons[i];
    uint8_t ch = channelFor(b);
    if ((b.mode == MODE_NOTE_MOMENTARY && state[i].pressed) ||
        (b.mode == MODE_NOTE_TOGGLE && state[i].toggled)) {
      sendNoteOff(ch, b.number);
    }
    state[i].toggled = false;
  }
  MidiUSB.flush();
}

void sendEvent(uint8_t i) {
  if (!monitorOn) return;
  uint8_t data[3] = {i, state[i].pressed, state[i].toggled};
  sendReply(REPLY_EVENT, data, 3);
}

void updateButtons() {
  unsigned long now = millis();
  for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
    ButtonState &s = state[i];
    bool reading = digitalRead(BUTTON_PINS[i]) == LOW;  // pressed = LOW (INPUT_PULLUP)
    if (reading != s.lastReading) {
      s.lastReading = reading;
      s.lastChange = now;
    } else if (reading != s.pressed && now - s.lastChange >= cfg.debounceMs) {
      s.pressed = reading;
      if (reading) onPress(i);
      else onRelease(i);
      MidiUSB.flush();
      sendEvent(i);
    }
  }
}

// ---------------------------------------------------------------------------
// MIDI in (SysEx from the configurator)
// ---------------------------------------------------------------------------
void handleSysex(const uint8_t *msg, uint8_t len) {
  if (len < sizeof(SYSEX_ID) + 1) return;
  for (uint8_t i = 0; i < sizeof(SYSEX_ID); i++) {
    if (msg[i] != SYSEX_ID[i]) return;  // not for us
  }
  uint8_t command = msg[sizeof(SYSEX_ID)];
  const uint8_t *data = msg + sizeof(SYSEX_ID) + 1;
  uint8_t dataLen = len - sizeof(SYSEX_ID) - 1;

  switch (command) {
    case CMD_IDENTIFY: {
      uint8_t id[4] = {FW_VERSION_MAJOR, FW_VERSION_MINOR, NUM_BUTTONS, CONFIG_LAYOUT_VERSION};
      sendReply(REPLY_IDENTITY, id, 4);
      break;
    }
    case CMD_GET_CONFIG:
      sendConfigReply();
      break;
    case CMD_SET_CONFIG: {
      if (dataLen != CONFIG_SIZE) {
        sendReply(REPLY_ERROR, &command, 1);
        break;
      }
      releaseAll();
      memcpy(&cfg, data, CONFIG_SIZE);
      sanitize(cfg);
      saveConfig();
      sendConfigReply();
      break;
    }
    case CMD_FACTORY_RESET:
      releaseAll();
      setDefaults(cfg);
      saveConfig();
      sendConfigReply();
      break;
    case CMD_MONITOR:
      monitorOn = dataLen > 0 && data[0];
      monitorUntil = millis() + MONITOR_TIMEOUT_MS;
      break;
    default:
      sendReply(REPLY_ERROR, &command, 1);
      break;
  }
}

void handleSysexByte(uint8_t b) {
  if (b == 0xF0) {
    rxInSysex = true;
    rxLen = 0;
    rxOverflow = false;
  } else if (!rxInSysex) {
    return;
  } else if (b == 0xF7) {
    rxInSysex = false;
    if (!rxOverflow) handleSysex(rxBuf, rxLen);
  } else if (b & 0x80) {
    rxInSysex = false;  // unexpected status byte: drop the message
  } else if (rxLen < sizeof(rxBuf)) {
    rxBuf[rxLen++] = b;
  } else {
    rxOverflow = true;
  }
}

void readMidi() {
  midiEventPacket_t p;
  while ((p = MidiUSB.read()).header != 0) {
    switch (p.header & 0x0F) {
      case 0x4:  // SysEx start or continue: 3 bytes
      case 0x7:  // SysEx ends with 3 bytes
        handleSysexByte(p.byte1);
        handleSysexByte(p.byte2);
        handleSysexByte(p.byte3);
        break;
      case 0x6:  // SysEx ends with 2 bytes
        handleSysexByte(p.byte1);
        handleSysexByte(p.byte2);
        break;
      case 0x5:  // SysEx ends with 1 byte
        handleSysexByte(p.byte1);
        break;
      default:   // ordinary MIDI messages are ignored
        break;
    }
  }
}

// ---------------------------------------------------------------------------
// Arduino entry points
// ---------------------------------------------------------------------------
void setup() {
  for (uint8_t i = 0; i < NUM_BUTTONS; i++) pinMode(BUTTON_PINS[i], INPUT_PULLUP);
  delay(10);  // let the pull-ups settle

  loadConfig();

  // Hold footswitch 1 while plugging in to restore the default settings.
  if (digitalRead(BUTTON_PINS[0]) == LOW) {
    setDefaults(cfg);
    saveConfig();
  }

  // Start from the current switch positions so nothing fires at power-up.
  for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
    bool down = digitalRead(BUTTON_PINS[i]) == LOW;
    state[i].pressed = down;
    state[i].lastReading = down;
    state[i].lastChange = millis();
    state[i].toggled = false;
  }
}

void loop() {
  readMidi();
  updateButtons();
  if (monitorOn && (long)(millis() - monitorUntil) > 0) monitorOn = false;
}
