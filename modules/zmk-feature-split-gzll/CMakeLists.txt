if(CONFIG_ZMK_SPLIT_GZLL)
  zephyr_library()

  zephyr_library_sources(
    src/gzll_glue.c
    src/gzll_common.c
  )

  if(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    zephyr_library_sources(src/gzll_central.c)
  else()
    zephyr_library_sources(src/gzll_peripheral.c)
  endif()

  zephyr_include_directories(src)
  zephyr_library_link_libraries(zephyr_interface)
endif()
