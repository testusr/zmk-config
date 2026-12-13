if(CONFIG_ZMK_BAT_SPLASH)
  zephyr_library()
  zephyr_library_sources(src/bat_splash.c src/bat_splash_img.c)
endif()
