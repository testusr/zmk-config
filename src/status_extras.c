/*
 * Changes to the nice!view status screens (as you look at the keyboard):
 *
 *   both halves, top row: battery on the left (bolt inside while charging),
 *     Bluetooth symbol + profile number on the right (USB symbol when typing
 *     over USB, X when the computer is not connected, gear while pairing)
 *
 *   left (central) half:
 *     - the five Bluetooth profile circles are blanked out; in their place a
 *       Caps Lock symbol and "num" / "scrl" show while those locks are on
 *
 *   right (peripheral) half:
 *     - the picture is blanked out
 *     - held modifiers as symbols under the top row, each in a fixed slot:
 *       control, option (alt), shift, command
 *     - while a layer other than Base is held: its name and a cheat sheet of
 *       the right-hand keys (generated from the keymap, see layer_map.c)
 *     - "rgb" at the bottom while the underglow is on ("low batt" during
 *       the low-battery pulse)
 *
 * Each indicator is drawn upright on a small canvas and rotated like ZMK's own
 * nice!view widgets, so it reads correctly on the portrait-mounted display.
 * An indicator is hidden while it has nothing to show, which lets the stock
 * screen show through.
 */

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <lvgl.h>

#include <zmk/display.h>

#define IS_CENTRAL (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))

#include "status_link.h"
#if IS_CENTRAL
#include <zmk/hid_indicators.h>
#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#endif
#else
#include <dt-bindings/zmk/modifiers.h>
#include <zmk/battery.h>
#include <zmk/split/bluetooth/peripheral.h>
#include "layer_map.h"
#if IS_ENABLED(CONFIG_ZMK_RGB_UNDERGLOW)
#include <zmk/rgb_underglow.h>
#endif
#if defined(CONFIG_SOC_SERIES_NRF52X)
#include <nrfx.h>
#endif
#endif

#define DISPLAY_LONG_SIDE 160 // nice!view: 160x68, long side runs top-to-bottom
#define DISPLAY_SHORT_SIDE 68
#define POLL_MS 300
#define WAIT_POLL_MS 50
#define WAIT_GIVE_UP_MS 10000

#define CF LV_COLOR_FORMAT_L8 // smallest format lv_draw_sw_rotate supports
#define CANVAS_BYTES(w, h)                                                                         \
    LV_CANVAS_BUF_SIZE(w, h, LV_COLOR_FORMAT_GET_BPP(CF), LV_DRAW_BUF_STRIDE_ALIGN)

#define INK                                                                                        \
    (IS_ENABLED(CONFIG_NICE_VIEW_WIDGET_INVERTED) ? lv_color_white() : lv_color_black())
#define PAPER                                                                                      \
    (IS_ENABLED(CONFIG_NICE_VIEW_WIDGET_INVERTED) ? lv_color_black() : lv_color_white())

#define TEXT_LEN 24

enum style {
    STYLE_CENTER,  // black text, centered; a leading CAPS_MARK draws the Caps Lock symbol
    STYLE_RIGHT,   // black text, right-aligned (like the stock top row)
    STYLE_BATTERY, // stock battery icon with bolt; text = battery percent
    STYLE_LAYER_MAP, // layer name + right-hand cheat sheet; text = layer index
    STYLE_MODS,      // modifier symbols in fixed slots; text = bitmask of held slots
};

#define CAPS_MARK '\x02' // in indicator text: draw the Caps Lock symbol here

struct indicator {
    /* position and size as you look at the keyboard (68 wide, 160 tall) */
    int16_t x, y, w, h;
    enum style style;
    void (*get_text)(char *out, size_t len);
    uint8_t *draw_buf;  // upright, w x h
    uint8_t *shown_buf; // rotated, h x w
    lv_obj_t *draw_canvas;
    lv_obj_t *shown_canvas;
    char current[TEXT_LEN];
};

#define INDICATOR(name, x_, y_, w_, h_, style_, fn)                                                \
    static uint8_t name##_draw[CANVAS_BYTES(w_, h_)];                                              \
    static uint8_t name##_shown[CANVAS_BYTES(h_, w_)];                                             \
    static struct indicator name = {.x = x_,                                                       \
                                    .y = y_,                                                       \
                                    .w = w_,                                                       \
                                    .h = h_,                                                       \
                                    .style = style_,                                               \
                                    .get_text = fn,                                                \
                                    .draw_buf = name##_draw,                                       \
                                    .shown_buf = name##_shown,                                     \
                                    .current = "\x01"}

/* Areas painted blank over parts of the stock screen (x, y, w, h). */
struct blank {
    int16_t x, y, w, h;
};

/* ---- shared: top-row output symbol ---- */

static void format_output(char *out, size_t len, uint8_t profile, uint8_t flags) {
    if (flags & BT_INFO_USB) {
        snprintf(out, len, LV_SYMBOL_USB);
    } else if (flags & BT_INFO_OPEN) {
        snprintf(out, len, LV_SYMBOL_SETTINGS " %d", profile + 1);
    } else if (flags & BT_INFO_CONNECTED) {
        snprintf(out, len, LV_SYMBOL_BLUETOOTH " %d", profile + 1);
    } else {
        snprintf(out, len, LV_SYMBOL_CLOSE " %d", profile + 1);
    }
}

/* ---- left half ---- */

#if IS_CENTRAL

// HID LED report bits
#define LED_NUM_LOCK BIT(0)
#define LED_CAPS_LOCK BIT(1)
#define LED_SCROLL_LOCK BIT(2)

static void locks_text(char *out, size_t len) {
    zmk_hid_indicators_t leds = zmk_hid_indicators_get_current_profile();
    bool num = leds & LED_NUM_LOCK, scrl = leds & LED_SCROLL_LOCK;
    snprintf(out, len, "%s%s%s%s", (leds & LED_CAPS_LOCK) ? "\x02" : "", num ? "num" : "",
             (num && scrl) ? " " : "", scrl ? "scrl" : "");
}

static void output_text(char *out, size_t len) {
#if IS_ENABLED(CONFIG_ZMK_BLE)
    uint8_t flags = 0;
    if (zmk_endpoint_get_selected().transport == ZMK_TRANSPORT_USB) {
        flags |= BT_INFO_USB;
    }
    if (zmk_ble_active_profile_is_open()) {
        flags |= BT_INFO_OPEN;
    }
    if (zmk_ble_active_profile_is_connected()) {
        flags |= BT_INFO_CONNECTED;
    }
    format_output(out, len, zmk_ble_active_profile_index(), flags);
#else
    out[0] = '\0';
#endif
}

INDICATOR(output, 34, 0, 34, 17, STYLE_RIGHT, output_text);
INDICATOR(locks, 0, 76, 68, 50, STYLE_CENTER, locks_text); // where the circles were
static struct indicator *const indicators[] = {&output, &locks};

static const struct blank blanks[] = {
    {0, 68, 68, 68}, // Bluetooth profile circles
};

/* ---- right half ---- */

#else

static void battery_text(char *out, size_t len) {
    bool vbus = false;
#if defined(CONFIG_SOC_SERIES_NRF52X) && defined(POWER_USBREGSTATUS_VBUSDETECT_Msk)
    // The right half has no USB stack, so ask the chip whether USB power is present.
    vbus = (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk) != 0;
#endif
    if (vbus) {
        snprintf(out, len, "%u", zmk_battery_state_of_charge());
    } else {
        out[0] = '\0'; // not charging: the stock battery icon shows through
    }
}

static void output_text(char *out, size_t len) {
    uint8_t profile, flags;
    if (!zmk_split_bt_peripheral_is_connected() || !bt_info_get(&profile, &flags)) {
        out[0] = '\0'; // not linked to the left half: stock X shows through
        return;
    }
    format_output(out, len, profile, flags);
}

static void rgb_text(char *out, size_t len) {
    out[0] = '\0';
#if IS_ENABLED(CONFIG_ZMK_RGB_UNDERGLOW)
    bool on = false;
    zmk_rgb_underglow_get_state(&on);
    if (!on) {
        return;
    }
    struct zmk_led_hsb color = zmk_rgb_underglow_calc_hue(0); // current color
    int effect = zmk_rgb_underglow_calc_effect(0);            // current effect
    if (effect == 1 && color.h == 0) {
        snprintf(out, len, "low batt"); // breathing red: battery warning
    } else {
        snprintf(out, len, "rgb");
    }
#endif
}

/* Modifier slots, left to right in the usual Mac order. */
enum { SLOT_CTRL, SLOT_ALT, SLOT_SHIFT, SLOT_CMD, SLOT_COUNT };

static void mods_text(char *out, size_t len) {
    uint8_t mods = 0;
    out[0] = '\0';
    if (!zmk_split_bt_peripheral_is_connected() || !status_link_mods(&mods) || mods == 0) {
        return;
    }
    unsigned slots = 0;
    if (mods & (MOD_LCTL | MOD_RCTL)) {
        slots |= 1 << SLOT_CTRL;
    }
    if (mods & (MOD_LALT | MOD_RALT)) {
        slots |= 1 << SLOT_ALT;
    }
    if (mods & (MOD_LSFT | MOD_RSFT)) {
        slots |= 1 << SLOT_SHIFT;
    }
    if (mods & (MOD_LGUI | MOD_RGUI)) {
        slots |= 1 << SLOT_CMD;
    }
    snprintf(out, len, "%u", slots);
}

static void layer_map_text(char *out, size_t len) {
    uint8_t layer = 0;
    out[0] = '\0';
    if (zmk_split_bt_peripheral_is_connected() && status_link_layer(&layer) && layer > 0 &&
        layer < layer_map_count) {
        snprintf(out, len, "%u", layer);
    }
}

INDICATOR(battery, 0, 0, 34, 17, STYLE_BATTERY, battery_text);
INDICATOR(output, 34, 0, 34, 17, STYLE_RIGHT, output_text);
INDICATOR(mods, 0, 22, 68, 15, STYLE_MODS, mods_text);
INDICATOR(layer_map, 0, 58, 68, 76, STYLE_LAYER_MAP, layer_map_text);
INDICATOR(rgb, 0, DISPLAY_LONG_SIDE - 22, 68, 22, STYLE_CENTER, rgb_text);
static struct indicator *const indicators[] = {&battery, &output, &mods, &layer_map, &rgb};

static const struct blank blanks[] = {
    {0, 18, 68, DISPLAY_LONG_SIDE - 18}, // picture
};

#endif

/* ---- drawing ---- */

LV_IMG_DECLARE(bolt); // from ZMK's nice!view widgets

static void fill(lv_layer_t *layer, int x, int y, int w, int h, lv_color_t color) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    lv_area_t area = {x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &dsc, &area);
}

// Same geometry as ZMK's nice!view draw_battery(), always with the bolt.
static void draw_charging_battery(lv_layer_t *layer, uint8_t level) {
    fill(layer, 0, 2, 29, 12, INK);
    fill(layer, 1, 3, 27, 10, PAPER);
    fill(layer, 2, 4, (level + 2) / 4, 8, INK);
    fill(layer, 30, 5, 3, 6, INK);
    fill(layer, 31, 6, 1, 4, PAPER);

    lv_draw_image_dsc_t img;
    lv_draw_image_dsc_init(&img);
    img.src = &bolt;
    lv_area_t coords = {9, -1, 9 + bolt.header.w - 1, -1 + bolt.header.h - 1};
    lv_draw_image(layer, &img, &coords);
}

// Caps Lock symbol (an outlined-style up arrow over a bar, like the key
// legend), 21 px wide and 24 px tall, top centered at cx. Built from
// rectangles so it needs no extra fonts or LVGL drawing options.
#define CAPS_SYMBOL_H 24
static void draw_caps_symbol(lv_layer_t *layer, int cx, int top) {
    for (int row = 0; row < 11; row++) { // arrow head, one pixel row at a time
        fill(layer, cx - row, top + row, 2 * row + 1, 1, INK);
    }
    fill(layer, cx - 4, top + 11, 9, 7, INK);  // stem
    fill(layer, cx - 6, top + 20, 13, 4, INK); // bar
}

static void draw_text(lv_layer_t *layer, const struct indicator *ind, const char *text) {
    const lv_font_t *font = &lv_font_montserrat_16;
    int line_h = lv_font_get_line_height(font);
    bool caps = text[0] == CAPS_MARK;
    if (caps) {
        text++;
    }

    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.font = font;
    label.color = INK;
    label.text = text;

    if (ind->style == STYLE_RIGHT) {
        label.align = LV_TEXT_ALIGN_RIGHT;
        lv_area_t area = {0, 0, ind->w - 1, ind->h - 1};
        lv_draw_label(layer, &label, &area);
        return;
    }

    // STYLE_CENTER: optional caps symbol, then the text, centered as a block
    int lines = text[0] == '\0' ? 0 : (strchr(text, '\n') != NULL ? 2 : 1);
    int gap = (caps && lines) ? 4 : 0;
    int block_h = (caps ? CAPS_SYMBOL_H : 0) + gap + lines * line_h;
    int y = (ind->h - block_h) / 2;
    if (y < 0) {
        y = 0;
    }
    if (caps) {
        draw_caps_symbol(layer, ind->w / 2, y);
        y += CAPS_SYMBOL_H + gap;
    }
    if (lines) {
        label.align = LV_TEXT_ALIGN_CENTER;
        lv_area_t area = {0, y, ind->w - 1, ind->h - 1};
        lv_draw_label(layer, &label, &area);
    }
}

#if !IS_CENTRAL
// Layer name, then the right half's inner five columns (3 rows) and its
// three thumbs, one small label per key; empty keys show as a dot.
#define CELL 13
static void draw_layer_map(lv_layer_t *layer, const struct indicator *ind, uint8_t index) {
    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.color = INK;
    label.align = LV_TEXT_ALIGN_CENTER;

    label.font = &lv_font_montserrat_16;
    label.text = layer_map_names[index];
    lv_area_t title = {0, 0, ind->w - 1, 16};
    lv_draw_label(layer, &label, &title);

    label.font = &lv_font_montserrat_10;
    int x0 = (ind->w - LAYER_MAP_COLS * CELL) / 2;
    for (int i = 0; i < LAYER_MAP_CELLS; i++) {
        int row = i / LAYER_MAP_COLS, col = i % LAYER_MAP_COLS; // thumbs: row 3, cols 0-2
        int x = x0 + col * CELL, y = 18 + row * (CELL + 1);
        const char *txt = layer_map_labels[index][i];
        if (txt[0] == '\0') {
            fill(layer, x + CELL / 2 - 1, y + CELL / 2 - 1, 2, 2, INK);
            continue;
        }
        label.text = txt;
        lv_area_t cell = {x - 2, y, x + CELL + 1, y + CELL - 1}; // a little room for 2 chars
        lv_draw_label(layer, &label, &cell);
    }
}
#endif

#if !IS_CENTRAL
// Modifier symbols as 1-bit pixel art (the screen fonts have no such glyphs).
struct glyph {
    uint8_t w, h;
    const char *rows[13];
};

static const struct glyph mod_glyphs[SLOT_COUNT] = {
    [SLOT_CTRL] = {11, 6, {
        ".....#.....",
        "....###....",
        "...##.##...",
        "..##...##..",
        ".##.....##.",
        "##.......##",
    }},
    [SLOT_ALT] = {13, 9, {
        "####....#####",
        "####....#####",
        "..##.........",
        "...##........",
        "....##.......",
        ".....##......",
        "......##.....",
        ".......######",
        ".......######",
    }},
    [SLOT_SHIFT] = {13, 13, {
        "......#......",
        ".....#.#.....",
        "....#...#....",
        "...#.....#...",
        "..#.......#..",
        ".#.........#.",
        "####.....####",
        "...#.....#...",
        "...#.....#...",
        "...#.....#...",
        "...#.....#...",
        "...#.....#...",
        "...#######...",
    }},
    [SLOT_CMD] = {11, 11, {
        ".##.....##.",
        "#..#...#..#",
        "#..#...#..#",
        ".#########.",
        "...#...#...",
        "...#...#...",
        "...#...#...",
        ".#########.",
        "#..#...#..#",
        "#..#...#..#",
        ".##.....##.",
    }},
};

static void draw_glyph(lv_layer_t *layer, const struct glyph *g, int cx, int cy) {
    int x0 = cx - g->w / 2, y0 = cy - g->h / 2;
    for (int y = 0; y < g->h; y++) {
        for (int x = 0; x < g->w; x++) { // runs of ink become one rectangle
            if (g->rows[y][x] != '#') {
                continue;
            }
            int run = 1;
            while (x + run < g->w && g->rows[y][x + run] == '#') {
                run++;
            }
            fill(layer, x0 + x, y0 + y, run, 1, INK);
            x += run - 1;
        }
    }
}

// One 17 px slot per modifier; a held one shows its symbol, others stay empty.
static void draw_mods(lv_layer_t *layer, const struct indicator *ind, unsigned slots) {
    int slot_w = ind->w / SLOT_COUNT;
    for (int i = 0; i < SLOT_COUNT; i++) {
        if (slots & (1u << i)) {
            draw_glyph(layer, &mod_glyphs[i], i * slot_w + slot_w / 2, ind->h / 2);
        }
    }
}
#endif

static void redraw(struct indicator *ind, const char *text) {
    lv_canvas_fill_bg(ind->draw_canvas, PAPER, LV_OPA_COVER);

    lv_layer_t layer;
    lv_canvas_init_layer(ind->draw_canvas, &layer);
    if (ind->style == STYLE_BATTERY) {
        draw_charging_battery(&layer, (uint8_t)atoi(text));
#if !IS_CENTRAL
    } else if (ind->style == STYLE_LAYER_MAP) {
        draw_layer_map(&layer, ind, (uint8_t)atoi(text));
    } else if (ind->style == STYLE_MODS) {
        draw_mods(&layer, ind, (unsigned)atoi(text));
#endif
    } else {
        draw_text(&layer, ind, text);
    }
    lv_canvas_finish_layer(ind->draw_canvas, &layer);

    // Same rotation as ZMK's nice!view widgets, so it reads upright.
    lv_draw_sw_rotate(lv_canvas_get_draw_buf(ind->draw_canvas)->data,
                      lv_canvas_get_draw_buf(ind->shown_canvas)->data, ind->w, ind->h,
                      lv_draw_buf_width_to_stride(ind->w, CF),
                      lv_draw_buf_width_to_stride(ind->h, CF), LV_DISPLAY_ROTATION_270, CF);
    lv_obj_invalidate(ind->shown_canvas);
}

static void update(struct indicator *ind) {
    char text[TEXT_LEN];
    ind->get_text(text, sizeof(text));
    if (strcmp(text, ind->current) == 0) {
        return;
    }
    strcpy(ind->current, text);

    if (text[0] == '\0') {
        lv_obj_add_flag(ind->shown_canvas, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    redraw(ind, text);
    lv_obj_remove_flag(ind->shown_canvas, LV_OBJ_FLAG_HIDDEN);
}

static void poll_cb(lv_timer_t *timer) {
    for (size_t i = 0; i < ARRAY_SIZE(indicators); i++) {
        update(indicators[i]);
    }
}

/* As you look at the keyboard, the display's right edge is the top and its
 * top edge is the left side. */
static void place(lv_obj_t *obj, int x, int y, int w, int h) {
    lv_obj_set_pos(obj, DISPLAY_LONG_SIDE - y - h, x);
    lv_obj_set_size(obj, h, w);
}

// Runs on the display work queue, after ZMK has loaded the status screen.
static void create_extras(struct k_work *work) {
    lv_obj_t *screen = lv_screen_active();

    for (size_t i = 0; i < ARRAY_SIZE(blanks); i++) {
        lv_obj_t *panel = lv_obj_create(screen);
        lv_obj_remove_style_all(panel);
        lv_obj_set_style_bg_color(panel, PAPER, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, LV_PART_MAIN);
        place(panel, blanks[i].x, blanks[i].y, blanks[i].w, blanks[i].h);
    }

    for (size_t i = 0; i < ARRAY_SIZE(indicators); i++) {
        struct indicator *ind = indicators[i];

        ind->draw_canvas = lv_canvas_create(screen);
        lv_canvas_set_buffer(ind->draw_canvas, ind->draw_buf, ind->w, ind->h, CF);
        lv_obj_add_flag(ind->draw_canvas, LV_OBJ_FLAG_HIDDEN); // scratch only

        ind->shown_canvas = lv_canvas_create(screen);
        lv_canvas_set_buffer(ind->shown_canvas, ind->shown_buf, ind->h, ind->w, CF);
        lv_obj_set_pos(ind->shown_canvas, DISPLAY_LONG_SIDE - ind->y - ind->h, ind->x);
        lv_obj_add_flag(ind->shown_canvas, LV_OBJ_FLAG_HIDDEN);
    }

    poll_cb(NULL);
    lv_timer_create(poll_cb, POLL_MS, NULL);
}

K_WORK_DEFINE(create_extras_work, create_extras);

/* ZMK starts the display from main(), after SYS_INIT hooks, so wait for it. */
static void wait_for_display(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(wait_work, wait_for_display);
static uint32_t waited_ms;

static void wait_for_display(struct k_work *work) {
    if (zmk_display_is_initialized()) {
        k_work_submit_to_queue(zmk_display_work_q(), &create_extras_work);
        return;
    }
    waited_ms += WAIT_POLL_MS;
    if (waited_ms < WAIT_GIVE_UP_MS) {
        k_work_schedule(&wait_work, K_MSEC(WAIT_POLL_MS));
    }
}

static int status_extras_init(void) {
    k_work_schedule(&wait_work, K_MSEC(WAIT_POLL_MS));
    return 0;
}

SYS_INIT(status_extras_init, APPLICATION, 99);
