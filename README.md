# MIDI Footcontroller (Arduino Pro Micro)

[![CI](https://github.com/ShivamHimatsingka/MIDI_Footcontroller_Arduino_ProMicro/actions/workflows/ci.yml/badge.svg)](https://github.com/ShivamHimatsingka/MIDI_Footcontroller_Arduino_ProMicro/actions/workflows/ci.yml)
![Arduino](https://img.shields.io/badge/Arduino-00878F?logo=arduino&logoColor=white)
![Board](https://img.shields.io/badge/board-Pro%20Micro%20%7C%20Leonardo-blue)
![MIDI](https://img.shields.io/badge/MIDI-USB%20class--compliant-orange)
![License](https://img.shields.io/badge/license-MIT-green)

A driver-free **8-button USB MIDI foot controller** built on an Arduino Pro Micro, with a
**browser-based configurator**. Each footswitch can send Program Change, Control Change or
Note messages, and you set them up from a web page instead of editing code.

**[▶ Open the configurator](https://shivamhimatsingka.github.io/MIDI_Footcontroller_Arduino_ProMicro/)**
(Chrome, Edge or Opera on a computer; there's a demo mode if you don't have the hardware yet)

---

## Features

- 8 momentary footswitches, each with its own mode, MIDI channel and values
- **Web configurator** over USB. No app to install, no re-uploading code to change settings
- Settings are stored on the board (EEPROM), so they survive unplugging
- 8 modes per footswitch: Program Change, Program Up/Down, CC Momentary/Toggle/Trigger,
  Note Momentary/Toggle (see the [table below](#footswitch-modes))
- Live MIDI monitor and footswitch indicators in the configurator
- Export and import your settings as a JSON file
- Class-compliant USB MIDI ([MIDIUSB](https://github.com/arduino-libraries/MIDIUSB)): works on macOS, Windows and Linux with no drivers
- Fast, non-blocking debounce (adjustable), so quick double-taps aren't missed
- Uses the internal pull-up resistors, so you don't need extra resistors

## Hardware

| Part | Qty | Notes |
| --- | --- | --- |
| Arduino Pro Micro (ATmega32U4) | 1 | Arduino Leonardo / Micro also work |
| Momentary footswitch (SPST, normally open) | 8 | Use **momentary** switches, not latching |
| Enclosure, wire, USB cable | – | Any sturdy box will do |

> ⚠️ The board **must have native USB** (ATmega32U4 or similar). Boards like the
> Arduino **Uno** and **Mega** will **not** work with this sketch.

### Wiring

Wire one leg of each switch to its digital pin and the other leg to **GND**.

| Footswitch | Pin | Default action |
| :---: | :---: | :---: |
| 1 | D2 | Program 0 |
| 2 | D3 | Program 1 |
| 3 | D4 | Program 2 |
| 4 | D5 | Program 3 |
| 5 | D6 | Program 4 |
| 6 | D7 | Program 5 |
| 7 | D8 | Program 6 |
| 8 | D9 | Program 7 |

```
  Pro Micro                Footswitch
  ┌────────┐
  │   D2 ──┼───────────────o  o──┐
  │        │                     │
  │  GND ──┼─────────────────────┘
  └────────┘
  (repeat for D3–D9; all switches can share one GND wire)
```

## Installation

You only need to do this once. After that, change settings in the configurator.

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. Install the **MIDIUSB** library: *Sketch → Include Library → Manage Libraries…*, search for
   `MIDIUSB` and install it.
3. Clone or download this repo and open `MidiFootcontroller/MidiFootcontroller.ino`.
4. Connect your board via USB and select it under *Tools → Board*
   (e.g. **Arduino Leonardo** for a Pro Micro, or the SparkFun Pro Micro board package).
5. Pick the correct port under *Tools → Port* and click **Upload**.

Out of the box it behaves like the original version: footswitches 1–8 send Program 0–7 on channel 1.

## Configuring

1. Plug in the footcontroller and open the
   **[configurator](https://shivamhimatsingka.github.io/MIDI_Footcontroller_Arduino_ProMicro/)**
   in Chrome, Edge or Opera.
2. Click **Connect** and allow MIDI access when the browser asks.
   The page picks the footcontroller's ports automatically. If it picks the wrong ones, choose them yourself.
3. Pick a mode, channel and values for each footswitch, then click **Save to device**.

Press a footswitch while the page is open and its indicator lights up. The MIDI monitor shows
exactly what it sent. Use **Export / Import** to back up settings or share them, and
**Factory reset** to go back to the defaults.

> On Windows, a MIDI device can usually be open in only one program at a time. Close the
> configurator (or your DAW) if one of them can't see the footcontroller.

### Footswitch modes

| Mode | On press | On release | Settings |
| --- | --- | --- | --- |
| **Off** | – | – | – |
| **Program Change** | Program *N* | – | Program 0–127 |
| **Program Up** | Next program, wrapping from *To* back to *From* | – | From, To |
| **Program Down** | Previous program, wrapping from *From* back to *To* | – | From, To |
| **CC Momentary** | CC *N* = press value | CC *N* = release value | CC #, press value, release value |
| **CC Toggle** | CC *N* alternates on value / off value | – | CC #, on value, off value |
| **CC Trigger** | CC *N* = value | – | CC #, value |
| **Note Momentary** | Note on | Note off | Note, velocity |
| **Note Toggle** | Note on, then note off on the next press | – | Note, velocity |

Each footswitch uses the **global channel** unless you give it its own channel (1–16).
Program Up/Down continue from the last program sent on that channel, so you can mix them
with Program Change footswitches (e.g. 6 presets + bank up/down).

> Program numbers are 0–127. Some gear and software display these as 1–128.

### Global settings

- **Global MIDI channel**: the channel used by every footswitch set to *Global*.
- **Debounce**: how long (1–127 ms) a switch must be stable before a press counts. Default 20 ms.
  Raise it if a noisy switch triggers twice.

### Factory reset without a computer

Hold **footswitch 1** while plugging in the USB cable. All settings go back to the defaults.

## Usage in your DAW / plugin

1. Enable the footcontroller as a MIDI input in your software.
2. Use **MIDI Learn** (or the app's PC/CC mapping) and press a footswitch to assign it.

Works with Logic Pro, Ableton Live, Reaper, Cubase, Neural DSP plugins, Guitar Rig,
Gig Performer, MainStage and most other software that accepts MIDI.

## Troubleshooting

| Problem | Fix |
| --- | --- |
| Board isn't detected as MIDI | Make sure it's a native-USB board (Pro Micro / Leonardo / Micro), not an Uno or Mega. |
| Compile error `MIDIUSB.h: No such file` | Install the **MIDIUSB** library (see Installation). |
| Configurator says "No reply from the device" | Upload the current firmware (the original sketch can't be configured), check the selected input/output ports, and close any other app that has the device open (Windows). |
| Configurator says Web MIDI isn't supported | Use Chrome, Edge or Opera on a computer. Safari and iOS don't support Web MIDI. |
| "MIDI access was blocked" | Allow MIDI for the page in the browser's site settings (the lock icon in the address bar), then reload. |
| Nothing happens in the DAW | Check the device is enabled as a MIDI input and listening on the right channel. Open the configurator and watch the MIDI monitor to see what's being sent. |
| Switch triggers twice | Increase **Debounce** in the configurator. |
| Switch always "pressed" | You probably used a latching or normally-closed switch. Use momentary, normally-open switches. |
| Settings are messed up | Click **Factory reset** in the configurator, or hold footswitch 1 while plugging in. |

## How it works

The configurator is a single static page ([`docs/index.html`](docs/index.html)) that talks to
the board with the [Web MIDI API](https://developer.mozilla.org/docs/Web/API/Web_MIDI_API).
Settings travel as SysEx messages, so the footcontroller stays a plain USB MIDI device.

<details>
<summary>SysEx protocol</summary>

All messages are `F0 7D 46 43 <command> <data…> F7`
(`7D` is the non-commercial manufacturer ID, `46 43` is `"FC"`).

| Direction | Command | Data | Meaning |
| --- | --- | --- | --- |
| host → device | `01` | – | Identify |
| host → device | `02` | – | Get settings |
| host → device | `03` | 42 bytes | Save settings (device replies with what it stored) |
| host → device | `04` | – | Factory reset |
| host → device | `05` | `00`/`01` | Footswitch events off/on (turns itself off 5 s after the last `05 01`) |
| device → host | `41` | fw major, fw minor, buttons, layout version | Identity |
| device → host | `42` | 42 bytes | Current settings |
| device → host | `50` | button, pressed, toggled | Footswitch event |
| device → host | `7F` | command | Error |

Settings layout (42 bytes): `global channel (1–16)`, `debounce ms (1–127)`, then for each of the
8 footswitches: `mode`, `channel (0 = global)`, `number`, `value A`, `value B`.
Mode IDs: 0 Off, 1 Program Change, 2 Program Up, 3 Program Down, 4 CC Momentary,
5 CC Toggle, 6 CC Trigger, 7 Note Momentary, 8 Note Toggle.

</details>

## Development

```bash
# Compile the firmware
arduino-cli compile --fqbn arduino:avr:leonardo MidiFootcontroller

# Run the protocol tests on your computer (no hardware needed)
g++ -std=c++17 -Wall -I tests/host/stubs tests/host/test.cpp -o fc_test && ./fc_test

# Preview the configurator locally (Web MIDI works on localhost)
python3 -m http.server --directory docs 8000
```

CI compiles the firmware for Leonardo and Micro and runs the protocol tests on every push.

## License

Released under the [MIT License](LICENSE).
