#pragma once

/*
 * Status the left (central) half sends to the right half's display.
 * See src/status_link.c.
 */

#include <stdbool.h>
#include <stdint.h>

/* Bluetooth flags */
#define BT_INFO_CONNECTED (1 << 0) // active profile has a host connected
#define BT_INFO_USB (1 << 1)       // keystrokes currently go out over USB
#define BT_INFO_OPEN (1 << 2)      // active profile not paired yet (pairing mode)

/* Fields (first behavior parameter) */
#define STATUS_LINK_BT 0     // value: profile index | flags << 8
#define STATUS_LINK_MODS 1   // value: held modifiers (MOD_LCTL ... MOD_RGUI bits)
#define STATUS_LINK_LAYER 2  // value: highest active layer index
#define STATUS_LINK_RGB 3    // value: RGB_STATUS_* bits

/* RGB status bits */
#define RGB_STATUS_ENABLED (1 << 0) // layer colors switched on with the RGB key
#define RGB_STATUS_WARNING (1 << 1) // low-battery warning showing

/* Last values received; each returns false until something has arrived. */
bool bt_info_get(uint8_t *profile_index, uint8_t *flags);
bool status_link_mods(uint8_t *mods);
bool status_link_layer(uint8_t *layer);
bool status_link_rgb(uint8_t *rgb);

/* Left half: send changed values now (for changes that raise no ZMK event). */
void status_link_refresh(void);
