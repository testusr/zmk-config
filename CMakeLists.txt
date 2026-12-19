if(CONFIG_ZMK_BAT_SPLASH OR CONFIG_ZMK_RGB_LAYERS OR CONFIG_ZMK_STATUS_EXTRAS)
  zephyr_library()
  zephyr_library_include_directories(${APPLICATION_SOURCE_DIR}/include)

  zephyr_library_sources_ifdef(CONFIG_ZMK_BAT_SPLASH src/bat_splash.c src/bat_splash_img.c)
  zephyr_library_include_directories(${CMAKE_CURRENT_LIST_DIR}/include)
  zephyr_library_sources_ifdef(CONFIG_ZMK_STATUS_EXTRAS src/status_extras.c src/status_link.c src/layer_map.c)

  # Layer colors and the battery warning are decided on the left (central) half,
  # which sends the commands to both halves.
  if(CONFIG_ZMK_RGB_LAYERS AND ((NOT CONFIG_ZMK_SPLIT) OR CONFIG_ZMK_SPLIT_ROLE_CENTRAL))
    zephyr_library_sources(src/rgb_layers.c)
  endif()

  # Left half only: notices when the right half connects, so both can resync.
  if(CONFIG_ZMK_SPLIT_BLE AND CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    zephyr_library_sources(src/split_link.c)
  endif()
endif()
