#!/usr/bin/env python3
"""Generate src/layer_map.c: the right-hand cheat sheet for the right nice!view.

Reads config/corne.keymap and, for every layer, takes the right half's five
inner columns (the outer pinky column is left out to fit the 68 px wide
screen) plus its three thumb keys, and turns each binding into a short label.

Run from the repo root after changing the keymap:
    python3 scripts/gen_layer_map.py
Add --preview to print the labels.
"""
import re
import sys

KEYMAP = "config/corne.keymap"
OUT = "src/layer_map.c"
COLS_PER_ROW = 12
RIGHT_INNER = [6, 7, 8, 9, 10]  # within a row: right half, inner five columns
THUMBS = [39, 40, 41]           # right thumbs, inner to outer

# LVGL symbol glyphs (in the Montserrat fonts); written to C as macro names
SYM = {
    "LEFT": "LV_SYMBOL_LEFT", "LEFT_ARROW": "LV_SYMBOL_LEFT",
    "RIGHT": "LV_SYMBOL_RIGHT", "RIGHT_ARROW": "LV_SYMBOL_RIGHT",
    "UP": "LV_SYMBOL_UP", "UP_ARROW": "LV_SYMBOL_UP",
    "DOWN": "LV_SYMBOL_DOWN", "DOWN_ARROW": "LV_SYMBOL_DOWN",
    "C_VOLUME_UP": "LV_SYMBOL_VOLUME_MAX", "C_VOL_UP": "LV_SYMBOL_VOLUME_MAX",
    "C_VOLUME_DOWN": "LV_SYMBOL_VOLUME_MID", "C_VOL_DN": "LV_SYMBOL_VOLUME_MID",
    "C_MUTE": "LV_SYMBOL_MUTE",
    "BSPC": "LV_SYMBOL_BACKSPACE", "BACKSPACE": "LV_SYMBOL_BACKSPACE",
    "ENTER": "LV_SYMBOL_NEW_LINE", "RET": "LV_SYMBOL_NEW_LINE", "RETURN": "LV_SYMBOL_NEW_LINE",
}

TEXT = {
    "LBKT": "[", "LEFT_BRACKET": "[", "RBKT": "]", "RIGHT_BRACKET": "]",
    "LPAR": "(", "LEFT_PARENTHESIS": "(", "RPAR": ")", "RIGHT_PARENTHESIS": ")",
    "LBRC": "{", "LEFT_BRACE": "{", "RBRC": "}", "RIGHT_BRACE": "}",
    "LT": "<", "LESS_THAN": "<", "GT": ">", "GREATER_THAN": ">",
    "GRAVE": "`", "TILDE": "~", "BSLH": "\\", "BACKSLASH": "\\", "PIPE": "|",
    "APOS": "'", "SQT": "'", "APOSTROPHE": "'", "DQT": '"', "DOUBLE_QUOTES": '"',
    "MINUS": "-", "KP_MINUS": "-", "EQUAL": "=", "KP_EQUAL": "=",
    "PLUS": "+", "KP_PLUS": "+", "ASTERISK": "*", "STAR": "*", "KP_MULTIPLY": "*",
    "KP_ASTERISK": "*", "FSLH": "/", "SLASH": "/", "KP_DIVIDE": "/", "KP_SLASH": "/",
    "PERCENT": "%", "PRCNT": "%", "DOLLAR": "$", "DLLR": "$", "HASH": "#", "POUND": "#",
    "CARET": "^", "AT": "@", "AT_SIGN": "@", "EXCL": "!", "EXCLAMATION": "!",
    "AMPS": "&", "AMPERSAND": "&", "SEMI": ";", "SEMICOLON": ";", "COLON": ":",
    "DOT": ".", "PERIOD": ".", "KP_DOT": ".", "COMMA": ",", "QMARK": "?",
    "QUESTION": "?", "UNDER": "_", "UNDERSCORE": "_",
    "SPACE": "sp", "TAB": "tb", "ESC": "es", "ESCAPE": "es", "CAPS": "cp",
    "LSHFT": "sh", "RSHFT": "sh", "LSHIFT": "sh", "RSHIFT": "sh",
    "LCTRL": "ct", "RCTRL": "ct", "LALT": "al", "RALT": "al", "LGUI": "cm", "RGUI": "cm",
    "HOME": "Hm", "END": "En", "PAGE_UP": "Pu", "PG_UP": "Pu",
    "PAGE_DOWN": "Pd", "PG_DN": "Pd", "DELETE": "Dl", "DEL": "Dl", "INSERT": "In",
}

SHIFTED = {"KP_PLUS": "+", "EQUAL": "+", "N1": "!", "N2": "@", "N3": "#", "N4": "$",
           "N5": "%", "N6": "^", "N7": "&", "N8": "*", "N9": "(", "N0": ")",
           "MINUS": "_", "SEMI": ":", "APOS": '"', "COMMA": "<", "DOT": ">",
           "FSLH": "?", "BSLH": "|", "GRAVE": "~", "LBKT": "{", "RBKT": "}"}

MOUSE = {"MB1": "m1", "LCLK": "m1", "MB2": "m2", "RCLK": "m2", "MB3": "m3", "MCLK": "m3",
         "MB4": "m4", "MB5": "m5"}


def key_label(code):
    """Label for a key code, as (kind, value): kind 'sym' or 'text'."""
    m = re.fullmatch(r"LS\((\w+)\)", code)
    if m:
        return ("text", SHIFTED.get(m.group(1), m.group(1)[:2]))
    if code in SYM:
        return ("sym", SYM[code])
    if code in TEXT:
        return ("text", TEXT[code])
    m = re.fullmatch(r"N(?:UMBER_)?(\d)", code)
    if m:
        return ("text", m.group(1))
    m = re.fullmatch(r"F(\d{1,2})", code)
    if m:
        return ("text", m.group(1))  # layer title says F-keys; shows 1..12
    if re.fullmatch(r"[A-Z]", code):
        return ("text", code)
    return ("text", code[:2].lower())


def binding_label(binding):
    parts = binding.split()
    name, args = parts[0], parts[1:]
    if name in ("&trans", "&none", "&studio_unlock", "&soft_off"):
        return ("text", "")
    if name == "&kp" and args:
        return key_label(" ".join(args))
    if name in ("&mt", "&lt") and len(args) >= 2:
        return key_label(args[-1])  # what it types when tapped
    if name == "&mkp" and args:
        return ("text", MOUSE.get(args[0], args[0][:2].lower()))
    if name == "&bt":
        return ("text", "bt")
    if name in ("&alt_lbkt", "&alt_rbkt"):  # I / O with the Alt overrides
        return ("text", "I" if name == "&alt_lbkt" else "O")
    if name == "&rgb_lt":
        return ("text", "rgb")
    if name.startswith("&macro"):
        return ("text", "mc")
    return ("text", name[1:3])


def parse_layers(text):
    keymap = text[text.index('compatible = "zmk,keymap";'):]
    layers = []
    for m in re.finditer(r'(\w+)\s*\{\s*(?:display-name\s*=\s*"([^"]*)";\s*)?bindings\s*=\s*<(.*?)>;',
                         keymap, re.S):
        node, name, body = m.groups()
        body = re.sub(r"//[^\n]*", "", body)
        bindings = [b.strip() for b in re.split(r"(?=&)", body) if b.strip()]
        layers.append((name or node, bindings))
    return layers


def c_string(kind, value):
    if kind == "sym":
        return value
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    layers = parse_layers(open(KEYMAP).read())
    rows = []
    for name, bindings in layers:
        if len(bindings) != 42:
            sys.exit(f"layer {name}: expected 42 bindings, found {len(bindings)}")
        cells = [binding_label(bindings[r * COLS_PER_ROW + c]) for r in range(3) for c in RIGHT_INNER]
        cells += [binding_label(bindings[i]) for i in THUMBS]
        rows.append((name, cells))

    if "--preview" in sys.argv:
        for name, cells in rows:
            print(f"== {name}")
            labels = [v.replace("LV_SYMBOL_", "")[:5] if k == "sym" else v for k, v in cells]
            for r in range(3):
                print("  " + " ".join(f"{l:>5}" for l in labels[r * 5:r * 5 + 5]))
            print("  " + " ".join(f"{l:>5}" for l in labels[15:]))
        return

    out = ["/*",
           " * Generated by scripts/gen_layer_map.py from config/corne.keymap - do not edit.",
           " * Right half, inner five columns x 3 rows, then the 3 thumbs (inner to outer).",
           " */", "", "#include <lvgl.h>", '#include "layer_map.h"', "",
           f"const uint8_t layer_map_count = {len(rows)};", "",
           "const char *const layer_map_names[] = {"]
    out += [f'    "{name}",' for name, _ in rows]
    out += ["};", "", "const char *const layer_map_labels[][LAYER_MAP_CELLS] = {"]
    for name, cells in rows:
        out.append(f"    /* {name} */")
        out.append("    {" + ", ".join(c_string(k, v) for k, v in cells) + "},")
    out += ["};", ""]
    open(OUT, "w").write("\n".join(out))
    print(f"wrote {OUT} ({len(rows)} layers)")


if __name__ == "__main__":
    main()
