/*
 * Tells the right half which Bluetooth profile the left half is using, so the
 * right display can show it.
 *
 * Only the left (central) half talks to the computer. Whenever its profile,
 * connection or output (USB/Bluetooth) changes, it invokes the global
 * &bt_info behavior; ZMK runs that on both halves, and the right half stores
 * the values for src/status_extras.c to display.
 */

#define DT_DRV_COMPAT zmk_behavior_bt_info

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/device.h>
#include <zephyr/sys/atomic.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>

#include "bt_info.h"

#define IS_CENTRAL (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))

/* profile index in bits 0-7, flags in bits 8-15; -1 = nothing received yet */
static atomic_t info = ATOMIC_INIT(-1);

bool bt_info_get(uint8_t *profile_index, uint8_t *flags) {
    atomic_val_t v = atomic_get(&info);
    if (v < 0) {
        return false;
    }
    *profile_index = v & 0xff;
    *flags = (v >> 8) & 0xff;
    return true;
}

/* ---- &bt_info behavior (runs on both halves) ---- */

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

static int on_bt_info_pressed(struct zmk_behavior_binding *binding,
                              struct zmk_behavior_binding_event event) {
    atomic_set(&info, (binding->param1 & 0xff) | ((binding->param2 & 0xff) << 8));
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_bt_info_released(struct zmk_behavior_binding *binding,
                               struct zmk_behavior_binding_event event) {
    return ZMK_BEHAVIOR_OPAQUE;
}

static const struct behavior_driver_api bt_info_driver_api = {
    .binding_pressed = on_bt_info_pressed,
    .binding_released = on_bt_info_released,
    .locality = BEHAVIOR_LOCALITY_GLOBAL,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .get_parameter_metadata = zmk_behavior_get_empty_param_metadata,
#endif
};

#define BT_INFO_INST(n)                                                                            \
    BEHAVIOR_DT_INST_DEFINE(n, NULL, NULL, NULL, NULL, POST_KERNEL,                                \
                            CONFIG_KERNEL_INIT_PRIORITY_DEFAULT, &bt_info_driver_api);

DT_INST_FOREACH_STATUS_OKAY(BT_INFO_INST)

#endif

/* ---- left half: send changes ---- */

#if IS_CENTRAL && IS_ENABLED(CONFIG_ZMK_BLE)

#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/event_manager.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
#include <zmk/events/split_peripheral_status_changed.h>
#include <zmk/events/position_state_changed.h>
#endif

#define SEND_DEBOUNCE_MS 100
#define RECONNECT_DELAY_MS 3000

static void send_info(struct k_work *work) {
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

    struct zmk_behavior_binding binding = {
        .behavior_dev = "bt_info",
        .param1 = zmk_ble_active_profile_index(),
        .param2 = flags,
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

K_WORK_DELAYABLE_DEFINE(send_work, send_info);

static int bt_info_listener(const zmk_event_t *eh) {
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
    const struct zmk_split_peripheral_status_changed *split =
        as_zmk_split_peripheral_status_changed(eh);
    if (split != NULL) {
        if (split->connected) {
            k_work_reschedule(&send_work, K_MSEC(RECONNECT_DELAY_MS));
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
#endif
    // profile switched, host connected/disconnected, or USB/BLE output changed
    k_work_reschedule(&send_work, K_MSEC(SEND_DEBOUNCE_MS));
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(bt_info, bt_info_listener);
ZMK_SUBSCRIPTION(bt_info, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(bt_info, zmk_endpoint_changed);
#if IS_ENABLED(CONFIG_ZMK_SPLIT)
ZMK_SUBSCRIPTION(bt_info, zmk_split_peripheral_status_changed);
#endif

#endif
