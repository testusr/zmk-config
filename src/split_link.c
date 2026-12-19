/*
 * Tells the left (central) half when the right half has connected.
 *
 * ZMK raises zmk_split_peripheral_status_changed only on the right half. The
 * left half needs it too, to resend the status and LED state the right half
 * missed (see status_link.c and rgb_layers.c), so raise it here when the
 * Bluetooth link to the right half comes up. It is raised a second time a
 * little later, because the first connection after pairing can take longer
 * until the right half accepts commands; resending twice does no harm.
 */

#include <zephyr/kernel.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>

#include <zmk/event_manager.h>
#include <zmk/events/split_peripheral_status_changed.h>

#define SECOND_NOTICE_MS 8000

static void raise_connected(struct k_work *work) {
    raise_zmk_split_peripheral_status_changed(
        (struct zmk_split_peripheral_status_changed){.connected = true});
}

static K_WORK_DEFINE(split_up_work, raise_connected);
static K_WORK_DELAYABLE_DEFINE(split_up_again_work, raise_connected);

static void on_connected(struct bt_conn *conn, uint8_t err) {
    struct bt_conn_info info;
    // The left half is "central" only towards the right half; computers
    // connect to it the other way round.
    if (err || bt_conn_get_info(conn, &info) || info.role != BT_CONN_ROLE_CENTRAL) {
        return;
    }
    k_work_submit(&split_up_work);
    k_work_reschedule(&split_up_again_work, K_MSEC(SECOND_NOTICE_MS));
}

BT_CONN_CB_DEFINE(split_link_callbacks) = {
    .connected = on_connected,
};
