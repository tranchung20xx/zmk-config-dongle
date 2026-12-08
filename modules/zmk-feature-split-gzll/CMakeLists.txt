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

  zephyr_include_directories(
    src
    ${CMAKE_SOURCE_DIR}/include
  )

  if(DEFINED ZEPHYR_NRFXLIB_MODULE_DIR)
    zephyr_include_directories(${ZEPHYR_NRFXLIB_MODULE_DIR}/gzll/include)
    if(TARGET gzll)
      zephyr_library_link_libraries(gzll)
    elseif(TARGET nrfxlib_gzll)
      zephyr_library_link_libraries(nrfxlib_gzll)
    else()
      file(GLOB_RECURSE GZLL_LIBS "${ZEPHYR_NRFXLIB_MODULE_DIR}/gzll/*.a")
      list(FILTER GZLL_LIBS INCLUDE REGEX "hard-float")
      if(NOT GZLL_LIBS)
        message(FATAL_ERROR "Could not find hard-float Gazell archive in ${ZEPHYR_NRFXLIB_MODULE_DIR}/gzll")
      endif()
      list(GET GZLL_LIBS 0 GZLL_LIB)
      zephyr_library_link_libraries(${GZLL_LIB})
    endif()
  else()
    message(FATAL_ERROR "ZEPHYR_NRFXLIB_MODULE_DIR is not defined; ensure sdk-nrfxlib is in west.yml")
  endif()

  zephyr_library_link_libraries(zephyr_interface)
endif()
