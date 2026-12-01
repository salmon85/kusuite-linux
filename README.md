# KuSuite for Linux

Editor for JAMJUM USB-MIDI keyboards.

## Run

Download the AppImage from Releases, then:

```bash
chmod +x KuSuite-x86_64.AppImage
./KuSuite-x86_64.AppImage
```

## Connect

1. Plug the keyboard in over USB.
2. Pick the keyboard's **MIDI 3** port (selected automatically when present).
3. Press **Connect**.

## Edit

- **Global** — device settings: curves, aftertouch, chord/scale/ARP, tempo,
  display and battery options. Changes go to the keyboard immediately.
- **Controls** — knobs, pads and key zones. Click a control to edit its type,
  channel, data value and range. Pad colours preview on the device as you pick
  them.
- **Preset 1–8** — select a slot, then **Read** to load it.
- **Save to device** — writes the settings and the current preset to the
  selected slot.

## Preset files

**Load Preset** and **Save Preset** read and write `.jk25` files. Raw `.bin`
files holding the 755-byte preset also work.

## Command line

```bash
kusuite --list                 # list MIDI ports
kusuite --info                 # device id and firmware string
kusuite --dump 0 preset.bin    # read slot 0..7
kusuite --restore 0 preset.bin # write and commit slot 0..7
kusuite --selftest             # read-only check
```

`--help` lists the rest.
