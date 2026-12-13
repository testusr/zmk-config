/*
 * Bat logo splash screen for the nice!view.
 *
 * Shows a full-screen image on LVGL's top layer (above the normal status
 * screen) right after the display starts, then removes it after
 * CONFIG_ZMK_BAT_SPLASH_DURATION_MS. The status screen keeps updating
 * underneath, so nothing is missed while the logo is shown.
 */

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <lvgl.h>

// From ZMK (app/include/zmk/display.h); declared here because that include
// directory is private to the ZMK app.
struct k_work_q *zmk_display_work_q(void);
bool zmk_display_is_initialized(void);

extern const lv_image_dsc_t bat_splash_img;

#define WAIT_POLL_MS 50
#define WAIT_GIVE_UP_MS 10000

static lv_obj_t *splash;

static void splash_done(lv_timer_t *timer) {
    if (splash != NULL) {
        lv_obj_delete(splash);
        splash = NULL;
    }
    lv_timer_delete(timer);
}

// Runs on the display work queue, the same thread as all other LVGL calls.
static void show_splash(struct k_work *work) {
    lv_color_t bg = IS_ENABLED(CONFIG_NICE_VIEW_WIDGET_INVERTED) ? lv_color_black()
                                                                  : lv_color_white();

    splash = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(splash);
    lv_obj_set_size(splash, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(splash, bg, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(splash, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_t *img = lv_image_create(splash);
    lv_image_set_src(img, &bat_splash_img);
    lv_obj_center(img);

    lv_timer_create(splash_done, CONFIG_ZMK_BAT_SPLASH_DURATION_MS, NULL);
}

static K_WORK_DEFINE(show_splash_work, show_splash);

// ZMK starts the display from main(), after SYS_INIT hooks, so wait for it.
static void wait_for_display(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(splash_wait_work, wait_for_display);
static uint32_t waited_ms;

static void wait_for_display(struct k_work *work) {
    if (zmk_display_is_initialized()) {
        // Queued behind ZMK's own display init, so the status screen exists.
        k_work_submit_to_queue(zmk_display_work_q(), &show_splash_work);
        return;
    }
    waited_ms += WAIT_POLL_MS;
    if (waited_ms < WAIT_GIVE_UP_MS) {
        k_work_schedule(&splash_wait_work, K_MSEC(WAIT_POLL_MS));
    }
}

static int bat_splash_init(void) {
    k_work_schedule(&splash_wait_work, K_MSEC(WAIT_POLL_MS));
    return 0;
}

SYS_INIT(bat_splash_init, APPLICATION, 99);
