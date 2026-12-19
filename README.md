# Corne wireless – ZMK config

ZMK firmware for a wireless Corne (3×6 + 3 thumbs per half) with
**nice!nano v2** controllers and **nice!view** displays. The layout matches my
Keebio Iris Vial layout (`iris_6x3_truehl.vil`), minus the Iris number row and
inner thumb keys.

- Keymap: [`config/corne.keymap`](config/corne.keymap)
- Settings: [`config/corne.conf`](config/corne.conf)
- Graphical editor for the keymap: [keymap-editor](https://nickcoutsos.github.io/keymap-editor/)

## Layout

Legend: `A/Ctl` = tap for A, hold for Ctrl (home-row mods). `▽` = same as
Base (falls through). `✕` = does nothing. `Cmd` = the GUI key (Windows key on
PC).

### 0 · Base

```
┌──────┬──────┬──────┬──────┬──────┬──────┐   ┌──────┬──────┬──────┬──────┬──────┬──────┐
│ Caps │  Q   │  W   │  E   │  R   │  T   │   │  Y   │  U   │  I   │  O   │  P   │  \   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│ Ctrl │ A/Ctl│ S/Alt│ D/Cmd│ F/Sft│  G   │   │  H   │ J/Sft│ K/Cmd│ L/Alt│ ;/Ctl│  '   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│ Shift│  Z   │  X   │  C   │  V   │  B   │   │  N   │  M   │  ,   │  .   │  /   │ -/Sft│
└──────┴──────┴──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┴──────┴──────┘
                     │ Tab  │ Esc  │Enter │   │ Bspc │Space │Shift │
                     │ (F)  │(Num) │(Sym) │   │(Nav) │      │      │
                     └──────┴──────┴──────┘   └──────┴──────┴──────┘
```

- Thumb keys: tap for the key, hold for the layer in brackets.
- **Alt+I** types `[` and **Alt+O** types `]` (Alt is not sent), as on the Iris.
- Home-row mods: 200 ms tapping term, "balanced" flavor.

### 1 · F-keys (hold Tab)

```
┌──────┬──────┬──────┬──────┬──────┬──────┐   ┌──────┬──────┬──────┬──────┬──────┬──────┐
│  ▽   │  ✕   │  ✕   │  ✕   │  ✕   │  ✕   │   │ F10  │  F7  │  F8  │  F9  │  ▽   │  ▽   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│  ▽   │ Ctrl │ Alt  │ Cmd  │Shift │  ✕   │   │ F11  │  F4  │  F5  │  F6  │  ▽   │  ▽   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│  ▽   │ Undo │ Cut  │ Copy │Paste │  ✕   │   │ F12  │  F1  │  F2  │  F3  │  ▽   │ RGB  │
└──────┴──────┴──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┴──────┴──────┘
                     │  ▽   │  ▽   │  ▽   │   │  [   │  ]   │  ▽   │
                     └──────┴──────┴──────┘   └──────┴──────┴──────┘
```

- Undo / Cut / Copy / Paste send Cmd+Z / X / C / V (macOS shortcuts).
- **RGB** switches the per-layer LED colors on and off (see [Underglow](#underglow)).

### 2 · Num (hold Esc)

```
┌──────┬──────┬──────┬──────┬──────┬──────┐   ┌──────┬──────┬──────┬──────┬──────┬──────┐
│BT clr│ BT 1 │ BT 2 │ BT 3 │ BT 4 │ BT 5 │   │  +   │  7   │  8   │  9   │  /   │  ▽   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│  ▽   │ Ctrl │ Alt  │ Cmd  │Shift │  ✕   │   │ -/Sft│  4   │  5   │  6   │  =   │  ▽   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│Studio│ Undo │ Cut  │ Copy │Paste │  ✕   │   │  *   │  1   │  2   │  3   │  %   │Studio│
└──────┴──────┴──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┴──────┴──────┘
                     │  ▽   │  ▽   │  ▽   │   │  ▽   │  0   │Enter │
                     └──────┴──────┴──────┘   └──────┴──────┴──────┘
```

- **BT 1–5** pick a Bluetooth profile (one per computer/device); **BT clr**
  forgets the pairing of the current profile.
- **Studio** unlocks [ZMK Studio](https://zmk.studio) for live keymap editing over USB.

### 3 · Nav (hold Backspace)

```
┌──────┬──────┬──────┬──────┬──────┬──────┐   ┌──────┬──────┬──────┬──────┬──────┬──────┐
│ Off  │  ▽   │  ▽   │  ▽   │  ▽   │ Vol+ │   │  ▽   │  ▽   │  ▽   │  ▽   │  ▽   │  ▽   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│  ▽   │ End  │ Home │ PgDn │  ▽   │ Mute │   │  ←   │  ↓   │  ↑   │  →   │  ▽   │  ▽   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│  ▽   │  ▽   │  ▽   │  ▽   │  ▽   │ Vol- │   │ Home │  ▽   │ R-clk│ M-clk│ Back │ Fwd  │
└──────┴──────┴──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┴──────┴──────┘
                     │  ▽   │  ▽   │  ▽   │   │  ▽   │  ▽   │  ▽   │
                     └──────┴──────┴──────┘   └──────┴──────┴──────┘
```

- **Off**: hold 3 seconds to switch the keyboard off completely (press reset
  to wake it).
- Bottom right: mouse buttons (right click, middle click, back, forward).

### 4 · Sym (hold Enter)

```
┌──────┬──────┬──────┬──────┬──────┬──────┐   ┌──────┬──────┬──────┬──────┬──────┬──────┐
│ Off  │  '   │  <   │  >   │  "   │  .   │   │  +   │  `   │  [   │  ]   │  \   │  ▽   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│  ▽   │  ▽   │ -/Alt│ +/Cmd│Shift │  #   │   │  |   │  ~   │  (   │  )   │  '   │  ▽   │
├──────┼──────┼──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┼──────┼──────┤
│  ▽   │  ^   │  /   │  *   │  ✕   │  ;   │   │  ~   │  $   │  {   │  }   │  -   │  ▽   │
└──────┴──────┴──────┼──────┼──────┼──────┤   ├──────┼──────┼──────┼──────┴──────┴──────┘
                     │  ▽   │  ▽   │  ▽   │   │  ▽   │  ▽   │  ▽   │
                     └──────┴──────┴──────┘   └──────┴──────┴──────┘
```

### 5 · Spare

Empty (everything falls through to Base). Not reachable from the keymap yet.

### Combos

Press both keys together:

| Keys | Result |
|------|--------|
| `Y` + `U` | Backspace |
| `U` + `I` | Backspace |
| `C` + `V` | Caps Lock |
| `M` + `,` | Enter |

Both keys must go down within 35 ms, and only if no other key was pressed in
the 150 ms before. That keeps fast rolls such as "you" from firing a combo.

## Displays

**Interactive preview:** download [`docs/display-preview.html`](docs/display-preview.html)
and open it in a browser to try layers, locks, modifiers, battery levels,
charging, pairing and the RGB key without flashing anything. It is a mock-up:
same layout and logic, but fonts differ slightly from the real screens.
Update it by hand when the screens change.

The nice!view screens, as you look at the keyboard:

**Both halves, top row:** battery (with a ⚡ bolt while charging) on the left;
Bluetooth symbol and profile number on the right (USB symbol when typing over
the cable, ✕ when no computer is connected, gear while pairing).

**Left half:**
- typing-speed (WPM) graph
- ⇪ symbol, `num` and `scrl` while Caps / Num / Scroll Lock are on
- name of the active layer at the bottom

**Right half:**
- held modifiers as symbols, each in a fixed slot: ⌃ ⌥ ⇧ ⌘
- while a layer other than Base is held: its name and a cheat sheet of the
  right-hand keys on that layer
- `rgb` at the bottom while the layer colors are switched on, `low batt`
  during the low-battery warning

**At power-on** both screens show a bat logo for 3 seconds.

**Wiring:** on each half, the nice!view's fifth pin (CS) needs a wire to **D0**,
the second pin from the USB end on the D1/D0 side. Do not use D1, the usual
choice in ZMK's guide: the Corne's LEDs use it too, and the screen then shows
light bars whenever the LEDs are on. The pin is set in `config/corne.overlay`.

## Underglow

The **RGB** key (F-keys layer, bottom right) switches the per-layer colors on
and off:

| Layer | Color |
|-------|-------|
| Base | off |
| F-keys | red |
| Num | blue |
| Nav | green |
| Sym | yellow |

**Pairing mode:** while the active Bluetooth profile is waiting to pair (a
new or cleared profile), both halves pulse blue until a device connects.

**Low battery:** when either half drops to 3% or lower, both halves turn red
and the half that needs charging pulses slowly. This shows even when the layer
colors are off and takes priority over the blue pairing pulse. Pressing the RGB key silences it until the battery has been
charged above 5%.

## Using and charging

- **USB:** plug the **left** half into the computer to type over the cable.
  It switches to USB automatically and back to Bluetooth when unplugged. The
  battery charges while plugged in.
- **Charging:** each half charges only through its own USB port. A Y-splitter
  cable or a two-port charger charges both at once.
- **Do not connect the TRRS cable** between the halves: this build does not use
  it, and plugging it in while the batteries are attached can short the
  controllers. Its data line (D0) also drives the screens here.

## Building and flashing

Every push to GitHub builds the firmware (GitHub Actions, see
[`build.yaml`](build.yaml)). Download the `firmware` artifact from the latest
run on the **Actions** tab. It contains:

- `corne_left …uf2` and `corne_right …uf2`: the firmware for each half
- `settings_reset …uf2`: clears pairings and saved settings

To flash a half: connect it with USB, double-press its reset button, and copy
the matching `.uf2` file to the `NICENANO` drive that appears. The half
restarts by itself.

**If the halves stop connecting to each other:** flash `settings_reset` to
both halves, then flash the normal firmware to both again, and re-pair with
your computer.

## Changing things

| To change | Edit |
|-----------|------|
| Keys and layers | `config/corne.keymap`, then run `python3 scripts/gen_layer_map.py` so the right screen's cheat sheet matches |
| Layer colors | `layer_colors` in `src/rgb_layers.c` |
| Brightness, low-battery level | `CONFIG_ZMK_RGB_LAYERS_*` in `Kconfig` (or override in `config/corne.conf`) |
| Startup logo | `scripts/gen_bat_splash.py`, then run it to regenerate `src/bat_splash_img.c` |
| Screen indicators | `src/status_extras.c` |

### Custom code

| File | Purpose |
|------|---------|
| `src/bat_splash.c`, `src/bat_splash_img.c` | Bat logo at startup |
| `src/status_extras.c` | Extra indicators on both screens |
| `src/split_link.c` | Tells the left half when the right half connects, so it resends screen and LED state |
| `src/status_link.c` | Sends Bluetooth profile, modifiers, layer and RGB state from the left half to the right half's screen |
| `src/layer_map.c` | Cheat-sheet labels (generated from the keymap) |
| `src/rgb_layers.c` | Per-layer colors, low-battery pulse, RGB key |
