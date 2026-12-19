/*
 * Per-layer underglow colors, plus a slow red pulse when a battery is low.
 *
 * Runs on the left (central) half only, which knows the active layer and both
 * battery levels. It drives the LEDs by invoking ZMK's own &rgb_ug behavior,
 * once for its own LEDs and once (over the split link) for the right half's,
 * so the two halves can differ: when a battery is low, both halves turn red
 * but only the half that needs charging pulses.
 *
 * While the active Bluetooth profile is waiting to pair, both halves pulse
 * blue (the low-battery warning still wins).
 *
 * &rgb_lt (the toggle key):
 *   - normally switches the layer colors on/off
 *   - while the low-battery pulse is showing, silences it until the battery
 *     is charged again
 */

#define DT_DRV_COMPAT zmk_behavior_rgb_layer_toggle

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/device.h>
#include <zephyr/logging/log.h>

#include <drivers/behavior.h>
#include <dt-bindings/zmk/rgb.h>

#include <zmk/behavior.h>
#include <zmk/keymap.h>
#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/battery_state_changed.h>
#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zmk/ble.h>
#include <zmk/events/ble_active_profile_changed.h>
#endif
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
#include <zmk/events/split_peripheral_status_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/split/central.h>
#endif
#if IS_ENABLED(CONFIG_ZMK_STATUS_EXTRAS)
#include "status_link.h"
#endif

LOG_MODULE_REGISTER(rgb_layers, CONFIG_ZMK_LOG_LEVEL);

/* Hue (0-359) and saturation (0-100) per layer index; -1 = LEDs off. */
struct layer_color {
    int16_t hue;
    uint8_t sat;
};

static const struct layer_color layer_colors[] = {
    {-1, 0},    // 0 Base:    off
    {0, 100},   // 1 F-keys:  red
    {240, 100}, // 2 Num:     blue
    {120, 100}, // 3 Nav:     green
    {60, 100},  // 4 Sym:     yellow
};

#define EFFECT_SOLID 0
#define EFFECT_BREATHE 1
#define LOW_BATTERY_HYSTERESIS 2 // percent above the threshold to clear the warning
#define APPLY_DEBOUNCE_MS 30
#define BOOT_DELAY_MS 2000
#define RECONNECT_DELAY_MS 3000

static bool layers_enabled;
static bool low_battery_silenced;
static uint8_t battery_left = 100;
static uint8_t battery_right = 100;
static uint8_t active_layer;

/* Each half's LEDs are commanded separately. */
enum half { HALF_LEFT, HALF_RIGHT, HALF_COUNT };

struct led_state {
    int on;         // -1 = unknown
    int effect;     // -1 = unknown
    int64_t color;  // -1 = unknown
};

/* What each half was last told, so only changes are sent. */
static struct led_state sent[HALF_COUNT] = {{-1, -1, -1}, {-1, -1, -1}};

static void invoke_rgb(enum half half, uint32_t cmd, uint32_t param) {
    struct zmk_behavior_binding binding = {
        .behavior_dev = "rgb_ug",
        .param1 = cmd,
        .param2 = param,
    };
    struct zmk_behavior_binding_event event = {
        .layer = 0,
        .position = 0,
        .timestamp = k_uptime_get(),
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
        .source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL,
#endif
    };
    int err = 0;
    if (half == HALF_LEFT) {
        err = behavior_keymap_binding_pressed(&binding, event);
    } else {
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
        err = zmk_split_central_invoke_behavior(0, &binding, event, true);
#endif
    }
    if (err < 0) {
        LOG_WRN("rgb_ug command %d to half %d failed (%d)", cmd, half, err);
    }
}

static bool low(uint8_t level) { return level <= CONFIG_ZMK_RGB_LAYERS_LOW_BATTERY_PCT; }

static bool battery_low(void) { return low(battery_left) || low(battery_right); }

#define PAIRING_HUE 240 // blue

static bool pairing(void) {
#if IS_ENABLED(CONFIG_ZMK_BLE)
    return zmk_ble_active_profile_is_open();
#else
    return false;
#endif
}

static struct led_state wanted(enum half half) {
    struct led_state st = {.on = 0, .effect = EFFECT_SOLID, .color = 0};

    if (battery_low() && !low_battery_silenced) {
        // Both halves red; only the half that needs charging pulses.
        uint8_t level = (half == HALF_LEFT) ? battery_left : battery_right;
        st.on = 1;
        st.effect = low(level) ? EFFECT_BREATHE : EFFECT_SOLID;
        st.color = RGB_COLOR_HSB_VAL(0, 100, CONFIG_ZMK_RGB_LAYERS_LOW_BATTERY_BRIGHTNESS);
    } else if (pairing()) {
        st.on = 1;
        st.effect = EFFECT_BREATHE;
        st.color = RGB_COLOR_HSB_VAL(PAIRING_HUE, 100, CONFIG_ZMK_RGB_LAYERS_BRIGHTNESS);
    } else if (layers_enabled && active_layer < ARRAY_SIZE(layer_colors) &&
               layer_colors[active_layer].hue >= 0) {
        st.on = 1;
        st.color = RGB_COLOR_HSB_VAL(layer_colors[active_layer].hue,
                                     layer_colors[active_layer].sat,
                                     CONFIG_ZMK_RGB_LAYERS_BRIGHTNESS);
    }
    return st;
}

#define RGB_STATUS_ENABLED_BIT (1 << 0) // same bits as RGB_STATUS_* in status_link.h
#define RGB_STATUS_WARNING_BIT (1 << 1)

/* For the right half's display: layer colors on, low-battery warning showing. */
uint8_t rgb_layers_status(void) {
    return (layers_enabled ? RGB_STATUS_ENABLED_BIT : 0) |
           ((battery_low() && !low_battery_silenced) ? RGB_STATUS_WARNING_BIT : 0);
}

static void apply(struct k_work *work) {
    for (int half = 0; half < (IS_ENABLED(CONFIG_ZMK_SPLIT) ? HALF_COUNT : 1); half++) {
        struct led_state want = wanted(half);
        struct led_state *was = &sent[half];

        if (want.on) {
            if (want.effect != was->effect) {
                invoke_rgb(half, RGB_EFS_CMD, want.effect);
                was->effect = want.effect;
            }
            if (want.color != was->color) {
                invoke_rgb(half, RGB_COLOR_HSB_CMD, want.color);
                was->color = want.color;
            }
        }
        if (want.on != was->on) {
            invoke_rgb(half, want.on ? RGB_ON_CMD : RGB_OFF_CMD, 0);
            was->on = want.on;
        }
    }
#if IS_ENABLED(CONFIG_ZMK_STATUS_EXTRAS)
    status_link_refresh(); // RGB key or warning may have changed
#endif
}

static K_WORK_DELAYABLE_DEFINE(apply_work, apply);

static void schedule_apply(int delay_ms) { k_work_reschedule(&apply_work, K_MSEC(delay_ms)); }

#if IS_ENABLED(CONFIG_ZMK_SPLIT)
// The right half has just connected and keeps whatever it last had (even from
// before a restart): tell it everything again.
static void resend_right(struct k_work *work) {
    sent[HALF_RIGHT] = (struct led_state){-1, -1, -1};
    apply(work);
}

static K_WORK_DELAYABLE_DEFINE(resend_right_work, resend_right);
#endif

static void battery_updated(void) {
    uint8_t lowest = MIN(battery_left, battery_right);
    if (lowest > CONFIG_ZMK_RGB_LAYERS_LOW_BATTERY_PCT + LOW_BATTERY_HYSTERESIS) {
        low_battery_silenced = false; // charged again: warn next time
    }
    schedule_apply(APPLY_DEBOUNCE_MS);
}

static int rgb_layers_listener(const zmk_event_t *eh) {
    if (as_zmk_layer_state_changed(eh) != NULL) {
        active_layer = zmk_keymap_highest_layer_active();
        schedule_apply(APPLY_DEBOUNCE_MS);
        return ZMK_EV_EVENT_BUBBLE;
    }

    const struct zmk_battery_state_changed *bat = as_zmk_battery_state_changed(eh);
    if (bat != NULL) {
        battery_left = bat->state_of_charge;
        battery_updated();
        return ZMK_EV_EVENT_BUBBLE;
    }

#if IS_ENABLED(CONFIG_ZMK_BLE)
    if (as_zmk_ble_active_profile_changed(eh) != NULL) {
        schedule_apply(APPLY_DEBOUNCE_MS); // pairing mode may have started or ended
        return ZMK_EV_EVENT_BUBBLE;
    }
#endif

#if IS_ENABLED(CONFIG_ZMK_SPLIT)
    const struct zmk_peripheral_battery_state_changed *pbat =
        as_zmk_peripheral_battery_state_changed(eh);
    if (pbat != NULL) {
        if (pbat->state_of_charge == 0) {
            return ZMK_EV_EVENT_BUBBLE; // ZMK reports 0 when the right half disconnects
        }
        battery_right = pbat->state_of_charge;
        battery_updated();
        return ZMK_EV_EVENT_BUBBLE;
    }

    const struct zmk_split_peripheral_status_changed *split =
        as_zmk_split_peripheral_status_changed(eh);
    if (split != NULL && split->connected) {
        // Wait until the connection is fully up.
        k_work_reschedule(&resend_right_work, K_MSEC(RECONNECT_DELAY_MS));
    }
#endif

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(rgb_layers, rgb_layers_listener);
ZMK_SUBSCRIPTION(rgb_layers, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(rgb_layers, zmk_battery_state_changed);
#if IS_ENABLED(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(rgb_layers, zmk_ble_active_profile_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
ZMK_SUBSCRIPTION(rgb_layers, zmk_peripheral_battery_state_changed);
ZMK_SUBSCRIPTION(rgb_layers, zmk_split_peripheral_status_changed);
#endif

static int rgb_layers_init(void) {
    // Both halves restore their last saved LED state at boot; take over once
    // things have settled.
    schedule_apply(BOOT_DELAY_MS);
    return 0;
}

SYS_INIT(rgb_layers_init, APPLICATION, 99);

/* ---- &rgb_lt behavior ---- */

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int on_rgb_lt_pressed(struct zmk_behavior_binding *binding,
                             struct zmk_behavior_binding_event event) {
    if (battery_low() && !low_battery_silenced) {
        low_battery_silenced = true;
    } else {
        layers_enabled = !layers_enabled;
    }
    schedule_apply(0);
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_rgb_lt_released(struct zmk_behavior_binding *binding,
                              struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api rgb_lt_driver_api = {
    .binding_pressed = on_rgb_lt_pressed,
    .binding_released = on_rgb_lt_released,
    .locality = BEHAVIOR_LOCALITY_CENTRAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};

#define RGB_LT_INST(n)                                                                             \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &rgb_lt_driver_api);

DT_INST_FOREACH_STATUS_OKAY(RGB_LT_INST)

#endif
