#pragma once

#include <stdbool.h>
#include <stdint.h>

#define BT_INFO_CONNECTED (1 << 0) // active profile has a host connected
#define BT_INFO_USB (1 << 1)       // keystrokes currently go out over USB
#define BT_INFO_OPEN (1 << 2)      // active profile not paired yet (pairing mode)

/* Last Bluetooth state sent by the left half. Returns false until known. */
bool bt_info_get(uint8_t *profile_index, uint8_t *flags);
