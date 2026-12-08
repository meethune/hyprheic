cmake_minimum_required(VERSION 3.30)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" hyprheic_version)
string(STRIP "${hyprheic_version}" hyprheic_version)
project(hyprheic VERSION "${hyprheic_version}" LANGUAGES CXX)

include(CTest)
include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
option(HYPRHEIC_BUILD_INSPECTOR "Build and install the standalone HEIC inspector" OFF)
option(HYPRHEIC_BUILD_SELECTOR "Build and install the wallpaper selector and inspector" OFF)
option(HYPRHEIC_INSTALL_SCHEDULER "Install the opt-in systemd user scheduler" OFF)

if(BUILD_TESTING OR HYPRHEIC_INSTALL_SCHEDULER)
  find_program(HYPRHEIC_BASH bash REQUIRED)
  find_program(HYPRHEIC_TIMEOUT timeout REQUIRED)
  find_program(HYPRHEIC_SLEEP sleep REQUIRED)
  function(configure_refresh destination hyprctl deadline ipc_timeout)
    set(refresh_hyprctl "${hyprctl}")
    set(refresh_deadline "${deadline}")
    set(refresh_ipc_timeout "${ipc_timeout}")
    configure_file(src/hyprheic-refresh.sh.in "${destination}" @ONLY
      FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
  endfunction()
endif()

if(HYPRHEIC_INSTALL_SCHEDULER)
  find_program(HYPRHEIC_HYPRCTL hyprctl REQUIRED)
  set(HYPRHEIC_SYSTEMD_USER_DIR "${CMAKE_INSTALL_LIBDIR}/systemd/user" CACHE STRING "Install directory for systemd user units")
  configure_refresh(hyprheic-refresh "${HYPRHEIC_HYPRCTL}" 25 2s)
  configure_file(src/systemd/hyprheic-refresh.service.in hyprheic-refresh.service @ONLY)
  install(PROGRAMS "${CMAKE_CURRENT_BINARY_DIR}/hyprheic-refresh" DESTINATION "${CMAKE_INSTALL_LIBEXECDIR}")
  install(FILES "${CMAKE_CURRENT_BINARY_DIR}/hyprheic-refresh.service" src/systemd/hyprheic-refresh.timer DESTINATION "${HYPRHEIC_SYSTEMD_USER_DIR}")
endif()

pkg_check_modules(HYPRLAND IMPORTED_TARGET hyprland>=0.57.2)
pkg_check_modules(LIBHEIF IMPORTED_TARGET libheif)
if(NOT HYPRLAND_FOUND OR NOT LIBHEIF_FOUND)
  message(FATAL_ERROR
    "hyprheic requires the Hyprland development headers (matching the running compositor) "
    "and libheif development files. See the pkg-config errors above and README.md.")
endif()

pkg_check_modules(JSON_GLIB REQUIRED IMPORTED_TARGET json-glib-1.0>=1.10)
add_library(wallpaper-config STATIC src/wallpaper-config.cpp)
set_target_properties(wallpaper-config PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
target_compile_features(wallpaper-config PUBLIC cxx_std_26)
target_link_libraries(wallpaper-config PUBLIC PkgConfig::JSON_GLIB)

add_library(wallpaper-ipc STATIC src/wallpaper-ipc.cpp)
set_target_properties(wallpaper-ipc PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
target_compile_features(wallpaper-ipc PUBLIC cxx_std_26)

add_library(hyprheic MODULE src/main.cpp)
set_target_properties(hyprheic PROPERTIES
  CXX_STANDARD 26
  CXX_STANDARD_REQUIRED ON
  CXX_EXTENSIONS OFF
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN ON)
target_compile_definitions(hyprheic PRIVATE HYPRHEIC_VERSION="${PROJECT_VERSION}")
target_compile_options(hyprheic PRIVATE
  $<$<CXX_COMPILER_ID:GNU>:-fno-gnu-unique>
  $<$<CXX_COMPILER_ID:Clang>:-Wno-return-type-c-linkage>)
set(plugin_exports "${CMAKE_CURRENT_SOURCE_DIR}/src/plugin-exports.map")
target_link_options(hyprheic PRIVATE "LINKER:--version-script=${plugin_exports}")
set_property(TARGET hyprheic APPEND PROPERTY LINK_DEPENDS "${plugin_exports}")
target_link_libraries(hyprheic PRIVATE PkgConfig::HYPRLAND wallpaper-config wallpaper-ipc)

install(TARGETS hyprheic LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DOCDIR}")

# HEIC metadata is parsed in-process. Require libplist's depth and node-expansion limits.
pkg_check_modules(H24 REQUIRED IMPORTED_TARGET libxml-2.0>=2.13 libplist-2.0>=2.8.1 glib-2.0)
add_library(heic-decoder STATIC src/heic-decoder.cpp src/heic-schedule.cpp)
set_target_properties(heic-decoder PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
target_compile_features(heic-decoder PUBLIC cxx_std_26)
target_link_libraries(heic-decoder PRIVATE PkgConfig::LIBHEIF PkgConfig::H24)
target_link_libraries(hyprheic PRIVATE heic-decoder)
target_sources(hyprheic PRIVATE src/wallpaper-geometry.cpp src/wallpaper-load.cpp)

pkg_check_modules(GIO REQUIRED IMPORTED_TARGET gio-2.0)
add_library(desktop-appearance STATIC src/desktop-appearance.cpp)
set_target_properties(desktop-appearance PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
target_compile_features(desktop-appearance PUBLIC cxx_std_26)
target_link_libraries(desktop-appearance PRIVATE PkgConfig::GIO)
target_link_libraries(hyprheic PRIVATE desktop-appearance)

if(BUILD_TESTING OR HYPRHEIC_BUILD_INSPECTOR OR HYPRHEIC_BUILD_SELECTOR)
  add_executable(heic-inspect src/heic-inspect.cpp)
  set_target_properties(heic-inspect PROPERTIES CXX_EXTENSIONS OFF)
  target_link_libraries(heic-inspect PRIVATE heic-decoder)
endif()

if(HYPRHEIC_BUILD_INSPECTOR OR HYPRHEIC_BUILD_SELECTOR)
  install(TARGETS heic-inspect RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

if(HYPRHEIC_BUILD_SELECTOR)
  pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)

  add_library(wallpaper-select STATIC src/wallpaper-select.cpp)
  set_target_properties(wallpaper-select PROPERTIES CXX_EXTENSIONS OFF)
  target_compile_features(wallpaper-select PUBLIC cxx_std_26)
  target_link_libraries(wallpaper-select PUBLIC PkgConfig::GIO PkgConfig::JSON_GLIB PRIVATE wallpaper-ipc)

  add_executable(hyprheic-select src/hyprheic-select.cpp)
  set_target_properties(hyprheic-select PROPERTIES CXX_EXTENSIONS OFF)
  target_link_libraries(hyprheic-select PRIVATE wallpaper-select wallpaper-config PkgConfig::GTK4)
  add_dependencies(hyprheic-select heic-inspect)
  install(TARGETS hyprheic-select RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()

if(BUILD_TESTING)
  set(refresh_stub "${CMAKE_CURRENT_BINARY_DIR}/scheduled-hyprctl-stub")
  configure_file(tests/scheduled-hyprctl-stub.sh "${refresh_stub}" @ONLY
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
  configure_refresh(test-hyprheic-refresh "${refresh_stub}" 2 0.5s)
  configure_refresh(test-hyprheic-refresh-deadline "${refresh_stub}" 1 2s)
  add_test(NAME wallpaper-scheduled-service COMMAND "${HYPRHEIC_BASH}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-scheduled-service.sh" "${CMAKE_CURRENT_BINARY_DIR}/test-hyprheic-refresh"
    "${CMAKE_CURRENT_BINARY_DIR}/test-hyprheic-refresh-deadline")
  set_tests_properties(wallpaper-scheduled-service PROPERTIES TIMEOUT 15)
  add_test(NAME plugin-exports COMMAND "${CMAKE_COMMAND}"
    "-DNM=${CMAKE_NM}"
    "-DPLUGIN=$<TARGET_FILE:hyprheic>"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-plugin-exports.cmake")

  add_executable(plugin-abi-guard tests/plugin-abi-guard.cpp)
  set_target_properties(plugin-abi-guard PROPERTIES
    CXX_STANDARD 26
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF)
  target_compile_definitions(plugin-abi-guard PRIVATE "HYPRHEIC_TEST_PLUGIN_PATH=\"$<TARGET_FILE:hyprheic>\"")
  pkg_check_modules(HYPRUTILS REQUIRED IMPORTED_TARGET hyprutils)
  target_link_libraries(plugin-abi-guard PRIVATE PkgConfig::HYPRLAND PkgConfig::HYPRUTILS ${CMAKE_DL_LIBS})
  # Expose the headless host stubs, but never interpose the module's client hash.
  target_link_options(plugin-abi-guard PRIVATE
    "LINKER:--export-dynamic-symbol=__hyprland_api_get_hash"
    "LINKER:--export-dynamic-symbol=registerHyprCtlCommand"
    "LINKER:--export-dynamic-symbol=unregisterHyprCtlCommand"
    "LINKER:--export-dynamic-symbol=addNotificationV2"
    "LINKER:--export-dynamic-symbol=_ZN3Log7CLoggerC[12]Ev"
    "LINKER:--export-dynamic-symbol=_ZN3Log7CLogger3log*"
    "LINKER:--export-dynamic-symbol=_ZN10CHyprColorC[12]E*"
    "LINKER:--export-dynamic-symbol=_ZN3IPC7Socket19SResponseC[12]E*"
    "LINKER:--export-dynamic-symbol=_ZN16NColorManagement12getPrimaries*"
    "LINKER:--export-dynamic-symbol=_ZN16NColorManagement17CImageDescription4from*"
    "LINKER:--export-dynamic-symbol=_ZN5Event3busEv"
    "LINKER:--export-dynamic-symbol=_ZN5State12monitorStateEv"
    "LINKER:--export-dynamic-symbol=_ZN6Render13IHyprRenderer13damageMonitor*"
    "LINKER:--export-dynamic-symbol=_ZN6Render13IHyprRenderer14addPassElement*"
    "LINKER:--export-dynamic-symbol=_ZN6Render2GL15CHyprOpenGLImpl14makeEGLCurrentEv"
    "LINKER:--export-dynamic-symbol=_ZN7Monitor8CMonitor8isMirrorEv"
    "LINKER:--export-dynamic-symbol=_ZN15CTexPassElementC[12]E*"
    "LINKER:--export-dynamic-symbol=_ZN16CRectPassElementC[12]E*"
    "LINKER:--export-dynamic-symbol=_ZTV15CTexPassElement"
    "LINKER:--export-dynamic-symbol=_ZTV16CRectPassElement"
    "LINKER:--export-dynamic-symbol=_ZTI15CTexPassElement"
    "LINKER:--export-dynamic-symbol=_ZTI16CRectPassElement"
    # Unoptimized and UBSan builds also reference base vtables and SDK RTTI.
    "LINKER:--export-dynamic-symbol=_ZTV12IPassElement"
    "LINKER:--export-dynamic-symbol=_ZTI12IPassElement"
    "LINKER:--export-dynamic-symbol=_ZTIN5State20CMonitorStateTrackerE"
    "LINKER:--export-dynamic-symbol=_ZTIN6Render13IHyprRendererE"
    "LINKER:--export-dynamic-symbol=_ZTIN6Render8ITextureE"
    "LINKER:--export-dynamic-symbol=_ZTIN7Monitor8CMonitorE"
    "LINKER:--export-dynamic-symbol=_ZN15CTexPassElement13needsLiveBlur*"
    "LINKER:--export-dynamic-symbol=_ZN15CTexPassElement19needsPrecomputeBlur*"
    "LINKER:--export-dynamic-symbol=_ZN15CTexPassElement7discard*"
    "LINKER:--export-dynamic-symbol=_ZN16CRectPassElement13needsLiveBlur*"
    "LINKER:--export-dynamic-symbol=_ZN16CRectPassElement19needsPrecomputeBlur*"
    "LINKER:--export-dynamic-symbol=_ZN12IPassElement4draw*"
    "LINKER:--export-dynamic-symbol=_ZN12IPassElement7discard*"
    "LINKER:--export-dynamic-symbol=_ZN12IPassElement13undiscardable*"
    "LINKER:--export-dynamic-symbol=_ZN12IPassElement18requiresFullDamage*"
    "LINKER:--export-dynamic-symbol=_ZN12IPassElement21disableSimplification*"
    "LINKER:--export-dynamic-symbol=g_pCompositor"
    "LINKER:--export-dynamic-symbol=_ZGV13g_pCompositor")
  add_dependencies(plugin-abi-guard hyprheic)
  add_test(NAME plugin-abi-match COMMAND plugin-abi-guard match)
  add_test(NAME plugin-abi-mismatch COMMAND plugin-abi-guard mismatch)

  add_executable(heic-decoder-test tests/heic-decoder.cpp)
  set_target_properties(heic-decoder-test PROPERTIES CXX_EXTENSIONS OFF)
  target_link_libraries(heic-decoder-test PRIVATE heic-decoder)
  add_executable(heic-schedule-test tests/heic-schedule.cpp)
  set_target_properties(heic-schedule-test PROPERTIES CXX_EXTENSIONS OFF)
  target_link_libraries(heic-schedule-test PRIVATE heic-decoder PkgConfig::H24)
  add_test(NAME heic-schedule COMMAND heic-schedule-test)
  set(fixtures "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  add_executable(plugin-wallpaper-load-test tests/plugin-wallpaper-load.cpp src/wallpaper-load.cpp)
  set_target_properties(plugin-wallpaper-load-test PROPERTIES CXX_EXTENSIONS OFF)
  target_link_libraries(plugin-wallpaper-load-test PRIVATE heic-decoder wallpaper-config wallpaper-ipc desktop-appearance PkgConfig::HYPRUTILS)
  add_executable(desktop-appearance-test tests/desktop-appearance.cpp)
  set_target_properties(desktop-appearance-test PROPERTIES CXX_EXTENSIONS OFF)
  target_link_libraries(desktop-appearance-test PRIVATE desktop-appearance PkgConfig::GIO)
  add_test(NAME desktop-appearance COMMAND desktop-appearance-test)
  set_tests_properties(desktop-appearance PROPERTIES TIMEOUT 15)
  foreach(mode IN ITEMS publication startup failure save-failure disconnect runtime-toasts supersession unload deferred fifo request-identity static random sequential sequential-retention)
    add_test(NAME plugin-wallpaper-${mode} COMMAND plugin-wallpaper-load-test "${mode}" "${fixtures}/primary.heic")
    set_tests_properties(plugin-wallpaper-${mode} PROPERTIES TIMEOUT 15)
  endforeach()
  add_test(NAME plugin-wallpaper-time COMMAND plugin-wallpaper-load-test time "${fixtures}/h24-nonfirst.heic")
  add_test(NAME plugin-wallpaper-refresh COMMAND plugin-wallpaper-load-test refresh "${fixtures}/h24-nonfirst.heic")
  add_test(NAME plugin-wallpaper-refresh-supersession COMMAND plugin-wallpaper-load-test refresh-supersession "${fixtures}/h24-nonfirst.heic")
  add_test(NAME plugin-wallpaper-appearance COMMAND plugin-wallpaper-load-test appearance "${fixtures}/appearance-apr.heic")
  add_test(NAME plugin-wallpaper-timezone COMMAND plugin-wallpaper-load-test timezone "${fixtures}/h24-nonfirst.heic")
  set_tests_properties(plugin-wallpaper-appearance plugin-wallpaper-time plugin-wallpaper-timezone plugin-wallpaper-refresh plugin-wallpaper-refresh-supersession PROPERTIES TIMEOUT 15)
  add_test(NAME heic-primary COMMAND heic-decoder-test primary "${fixtures}/primary.heic")
  add_test(NAME heic-nclx COMMAND heic-decoder-test nclx "${fixtures}/plain.heic")
  add_test(NAME heic-no-profile COMMAND heic-decoder-test no-profile "${fixtures}/no-profile.heic")
  add_test(NAME heic-missing COMMAND heic-decoder-test invalid "${fixtures}/missing.heic")
  add_test(NAME heic-malformed COMMAND heic-decoder-test invalid "${fixtures}/README.md")
  add_test(NAME heic-h24-frame-order COMMAND heic-decoder-test h24-frame-order "${fixtures}/h24-invalid.heic")
  add_test(NAME heic-h24-reordered-public-frames COMMAND heic-decoder-test h24-frame-order "${fixtures}/h24-reordered.heic")
  add_test(NAME heic-appearance COMMAND heic-decoder-test appearance "${fixtures}/appearance-apr.heic")
  add_test(NAME heic-appearance-ambiguous COMMAND heic-decoder-test appearance-ambiguous "${fixtures}/appearance-reordered.heic")
  add_test(NAME heic-appearance-h24-ap COMMAND heic-decoder-test appearance-h24-ap "${fixtures}/appearance-h24-ap.heic")
  foreach(mode IN ITEMS frame-secondary frame-invalid)
    add_test(NAME heic-${mode} COMMAND heic-decoder-test "${mode}" "${fixtures}/primary.heic")
  endforeach()
  foreach(mode IN ITEMS frame-order frame-tiled frame-unsupported)
    add_test(NAME heic-${mode} COMMAND heic-decoder-test "${mode}" "${fixtures}/indexed.heic")
  endforeach()
  foreach(alpha IN ITEMS straight premultiplied)
    add_test(NAME heic-wallpaper-${alpha}-alpha COMMAND heic-decoder-test "wallpaper-${alpha}-alpha" "${fixtures}/alpha-${alpha}.heic")
  endforeach()
  add_test(NAME heic-wallpaper-pixel-budget COMMAND heic-decoder-test wallpaper-pixel-budget "${fixtures}/indexed.heic")
  add_test(NAME heic-wallpaper-context-pixel-budget COMMAND heic-decoder-test wallpaper-context-pixel-budget "${fixtures}/alpha-straight.heic")

  function(add_inspect_test mode input)
    add_test(NAME heic-inspect-${mode} COMMAND "${CMAKE_COMMAND}"
      "-DINSPECTOR=$<TARGET_FILE:heic-inspect>" "-DINPUT=${fixtures}/${input}" "-DMODE=${mode}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-heic-inspect.cmake")
  endfunction()
  add_inspect_test(summary primary.heic)
  add_inspect_test(h24 h24-nonfirst.heic)
  add_inspect_test(h24-invalid h24-invalid.heic)
  add_inspect_test(h24-reordered h24-reordered.heic)
  add_inspect_test(missing missing.heic)
  add_inspect_test(malformed README.md)
  add_inspect_test(non-heic white.avif)
  add_inspect_test(write-failure plain.heic)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(run-with-closed-stdout-pipe tests/run-with-closed-stdout-pipe.cpp)
    target_compile_definitions(run-with-closed-stdout-pipe PRIVATE
      "HYPRHEIC_TEST_INSPECTOR_PATH=\"$<TARGET_FILE:heic-inspect>\""
      "HYPRHEIC_TEST_INSPECTOR_FIXTURE=\"${fixtures}/primary.heic\"")
    add_dependencies(run-with-closed-stdout-pipe heic-inspect)
    add_test(NAME heic-inspect-broken-pipe COMMAND "${CMAKE_COMMAND}"
      "-DBROKEN_PIPE_RUNNER=$<TARGET_FILE:run-with-closed-stdout-pipe>" "-DMODE=broken-pipe"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-heic-inspect.cmake")
  endif()

  if(HYPRHEIC_BUILD_SELECTOR)
    add_executable(wallpaper-select-test tests/wallpaper-select.cpp)
    set_target_properties(wallpaper-select-test PROPERTIES CXX_EXTENSIONS OFF)
    target_link_libraries(wallpaper-select-test PRIVATE wallpaper-select)
    add_dependencies(wallpaper-select-test heic-inspect)
    add_test(NAME wallpaper-select COMMAND wallpaper-select-test "$<TARGET_FILE:heic-inspect>" "${fixtures}/primary.heic")
    add_executable(selector-no-display-test tests/selector-no-display.cpp)
    set_target_properties(selector-no-display-test PROPERTIES CXX_EXTENSIONS OFF)
    target_compile_features(selector-no-display-test PRIVATE cxx_std_23)
    target_link_libraries(selector-no-display-test PRIVATE PkgConfig::GIO)
    add_dependencies(selector-no-display-test hyprheic-select)
    add_test(NAME selector-no-display COMMAND selector-no-display-test "$<TARGET_FILE:hyprheic-select>" "${fixtures}/primary.heic")
    set_tests_properties(wallpaper-select selector-no-display PROPERTIES TIMEOUT 30)
  endif()
  add_executable(wallpaper-config-test tests/wallpaper-config.cpp)
  set_target_properties(wallpaper-config-test PROPERTIES CXX_EXTENSIONS OFF)
  target_link_libraries(wallpaper-config-test PRIVATE wallpaper-config)
  add_test(NAME wallpaper-config COMMAND wallpaper-config-test)
  set_tests_properties(wallpaper-config PROPERTIES TIMEOUT 30)
  add_executable(wallpaper-geometry-test tests/wallpaper-geometry.cpp src/wallpaper-geometry.cpp)
  set_target_properties(wallpaper-geometry-test PROPERTIES CXX_EXTENSIONS OFF)
  target_compile_features(wallpaper-geometry-test PRIVATE cxx_std_26)
  add_test(NAME wallpaper-geometry COMMAND wallpaper-geometry-test)
  add_executable(wallpaper-outputs-test tests/wallpaper-outputs.cpp)
  set_target_properties(wallpaper-outputs-test PROPERTIES CXX_EXTENSIONS OFF)
  target_compile_features(wallpaper-outputs-test PRIVATE cxx_std_26)
  add_test(NAME wallpaper-outputs COMMAND wallpaper-outputs-test)
endif()
