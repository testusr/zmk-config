/*
 * Sends status from the left half to the right half's display.
 *
 * Only the left (central) half knows the Bluetooth profile, the held
 * modifiers, the active layer and whether the RGB layer colors are on. Whenever one of them changes it invokes the
 * global &statlink behavior with (field, value); ZMK runs that on both
 * halves, and the right half stores the values for src/status_extras.c.
 */

#define DT_DRV_COMPAT zmk_behavior_status_link

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/device.h>
#include <zephyr/sys/atomic.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include "status_link.h"

#define IS_CENTRAL (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))

/* -1 = nothing received yet */
static atomic_t bt_value = ATOMIC_INIT(-1);
static atomic_t mods_value = ATOMIC_INIT(-1);
static atomic_t layer_value = ATOMIC_INIT(-1);
static atomic_t rgb_value = ATOMIC_INIT(-1);

bool bt_info_get(uint8_t *profile_index, uint8_t *flags) {
    atomic_val_t v = atomic_get(&bt_value);
    if (v < 0) {
        return false;
    }
    *profile_index = v & 0xff;
    *flags = (v >> 8) & 0xff;
    return true;
}

bool status_link_mods(uint8_t *mods) {
    atomic_val_t v = atomic_get(&mods_value);
    if (v < 0) {
        return false;
    }
    *mods = v & 0xff;
    return true;
}

bool status_link_layer(uint8_t *layer) {
    atomic_val_t v = atomic_get(&layer_value);
    if (v < 0) {
        return false;
    }
    *layer = v & 0xff;
    return true;
}

bool status_link_rgb(uint8_t *rgb) {
    atomic_val_t v = atomic_get(&rgb_value);
    if (v < 0) {
        return false;
    }
    *rgb = v & 0xff;
    return true;
}

/* Node name in config/corne.overlay. ZMK cuts longer names off when sending them
 * to the right half, which then finds no such behavior and ignores the message. */
#define STATUS_LINK_DEV "statlink"
#define SPLIT_NAME_MAX 8 // ZMK_SPLIT_RUN_BEHAVIOR_DEV_LEN - 1
BUILD_ASSERT(sizeof(STATUS_LINK_DEV) - 1 <= SPLIT_NAME_MAX, "name too long for the split link");
BUILD_ASSERT(DT_NODE_EXISTS(DT_PATH(behaviors, statlink)), "statlink missing in corne.overlay");

/* ---- &statlink behavior (runs on both halves) ---- */

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int on_status_link_pressed(struct zmk_behavior_binding *binding,
                                  struct zmk_behavior_binding_event event) {
    atomic_val_t value = binding->param2 & 0xffff;
    switch (binding->param1) {
    case STATUS_LINK_BT:
        atomic_set(&bt_value, value);
        break;
    case STATUS_LINK_MODS:
        atomic_set(&mods_value, value & 0xff);
        break;
    case STATUS_LINK_LAYER:
        atomic_set(&layer_value, value & 0xff);
        break;
    case STATUS_LINK_RGB:
        atomic_set(&rgb_value, value & 0xff);
        break;
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_status_link_released(struct zmk_behavior_binding *binding,
                                   struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api status_link_driver_api = {
    .binding_pressed = on_status_link_pressed,
    .binding_released = on_status_link_released,
    .locality = BEHAVIOR_LOCALITY_GLOBAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};

#define STATUS_LINK_INST(n)                                                                        \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &status_link_driver_api);

DT_INST_FOREACH_STATUS_OKAY(STATUS_LINK_INST)

#endif

/* ---- left half: send changes ---- */

#if IS_CENTRAL

#include <zmk/hid.h>
#include <zmk/keymap.h>
#include <zmk/event_manager.h>
#include <zmk/events/keycode_state_changed.h>
#include <zmk/events/layer_state_changed.h>
#if IS_ENABLED(CONFIG_ZMK_BLE)
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#endif
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
#include <zmk/events/split_peripheral_status_changed.h>
#include <zmk/events/position_state_changed.h>
#endif

#if IS_ENABLED(CONFIG_ZMK_RGB_LAYERS)
uint8_t rgb_layers_status(void); // src/rgb_layers.c: RGB_STATUS_* bits
#endif

#define SEND_DEBOUNCE_MS 20
#define RECONNECT_DELAY_MS 3000

/* Last values sent, so only changes go over the air; -1 = send next time. */
static int32_t sent[4] = {-1, -1, -1, -1};

static int32_t current_value(int field) {
    switch (field) {
    case STATUS_LINK_BT: {
#if IS_ENABLED(CONFIG_ZMK_BLE)
        uint8_t flags = 0;
        if (zmk_ble_active_profile_is_connected()) {
            flags |= BT_INFO_CONNECTED;
        }
        if (zmk_endpoint_get_selected().transport == ZMK_TRANSPORT_USB) {
            flags |= BT_INFO_USB;
        }
        if (zmk_ble_active_profile_is_open()) {
            flags |= BT_INFO_OPEN;
        }
        return (zmk_ble_active_profile_index() & 0xff) | (flags << 8);
#else
        return -1;
#endif
    }
    case STATUS_LINK_MODS:
        return zmk_hid_get_explicit_mods();
    case STATUS_LINK_LAYER:
        return zmk_keymap_highest_layer_active();
    case STATUS_LINK_RGB:
#if IS_ENABLED(CONFIG_ZMK_RGB_LAYERS)
        return rgb_layers_status();
#else
        return -1;
#endif
    }
    return -1;
}

static void send_field(int field, int32_t value) {
    struct zmk_behavior_binding binding = {
        .behavior_dev = STATUS_LINK_DEV,
        .param1 = field,
        .param2 = value,
    };
    struct zmk_behavior_binding_event event = {
        .layer = 0,
        .position = 0,
        .timestamp = k_uptime_get(),
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
        .source = ZMK_POSITION_STATE_CHANGE_SOURCE_LOCAL,
#endif
    };
    zmk_behavior_invoke_binding(&binding, event, true);
}

static void send_changes(struct k_work *work) {
    for (size_t field = 0; field < ARRAY_SIZE(sent); field++) {
        int32_t value = current_value(field);
        if (value >= 0 && value != sent[field]) {
            send_field(field, value);
            sent[field] = value;
        }
    }
}

static K_WORK_DELAYABLE_DEFINE(send_work, send_changes);

void status_link_refresh(void) { k_work_reschedule(&send_work, K_MSEC(SEND_DEBOUNCE_MS)); }

#if IS_ENABLED(CONFIG_ZMK_SPLIT)
// The right half has just connected and knows nothing yet: send everything.
static void resend_all(struct k_work *work) {
    for (size_t i = 0; i < ARRAY_SIZE(sent); i++) {
        sent[i] = -1;
    }
    send_changes(work);
}

static K_WORK_DELAYABLE_DEFINE(resend_work, resend_all);
#endif

static int status_link_listener(const zmk_event_t *eh) {
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
    const struct zmk_split_peripheral_status_changed *split =
        as_zmk_split_peripheral_status_changed(eh);
    if (split != NULL) {
        if (split->connected) {
            k_work_reschedule(&resend_work, K_MSEC(RECONNECT_DELAY_MS));
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
#endif
    // profile/connection/output, modifier key or layer changed
    k_work_reschedule(&send_work, K_MSEC(SEND_DEBOUNCE_MS));
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(status_link, status_link_listener);
ZMK_SUBSCRIPTION(status_link, zmk_keycode_state_changed);
ZMK_SUBSCRIPTION(status_link, zmk_layer_state_changed);
#if IS_ENABLED(CONFIG_ZMK_BLE)
ZMK_SUBSCRIPTION(status_link, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(status_link, zmk_endpoint_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
ZMK_SUBSCRIPTION(status_link, zmk_split_peripheral_status_changed);
#endif

#endif
