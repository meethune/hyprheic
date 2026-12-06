cmake_minimum_required(VERSION 3.30)
project(hyprheic VERSION 0.1.0 LANGUAGES CXX)

include(CTest)
include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)

pkg_check_modules(HYPRLAND IMPORTED_TARGET hyprland>=0.57.2)
pkg_check_modules(LIBHEIF IMPORTED_TARGET libheif)
if(NOT HYPRLAND_FOUND OR NOT LIBHEIF_FOUND)
  message(FATAL_ERROR
    "hyprheic requires the Hyprland development headers (matching the running compositor) "
    "and libheif development files. See the pkg-config errors above and README.md.")
endif()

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
target_link_libraries(hyprheic PRIVATE PkgConfig::HYPRLAND PkgConfig::LIBHEIF)

install(TARGETS hyprheic LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DOCDIR}")

if(BUILD_TESTING)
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
  # Export only the host functions the plugin needs; leave its own client hash alone.
  target_link_options(plugin-abi-guard PRIVATE
    "LINKER:--export-dynamic-symbol=__hyprland_api_get_hash"
    "LINKER:--export-dynamic-symbol=_ZN3Log7CLoggerC[12]Ev"
    "LINKER:--export-dynamic-symbol=_ZN10CHyprColorC[12]Effff")
  add_dependencies(plugin-abi-guard hyprheic)
  add_test(NAME plugin-abi-match COMMAND plugin-abi-guard match)
  add_test(NAME plugin-abi-mismatch COMMAND plugin-abi-guard mismatch)

  add_library(heic-decoder STATIC src/heic-decoder.cpp)
  set_target_properties(heic-decoder PROPERTIES CXX_EXTENSIONS OFF)
  target_compile_features(heic-decoder PUBLIC cxx_std_26)
  target_link_libraries(heic-decoder PRIVATE PkgConfig::LIBHEIF)

  add_executable(heic-decoder-test tests/heic-decoder.cpp)
  set_target_properties(heic-decoder-test PROPERTIES CXX_EXTENSIONS OFF)
  target_link_libraries(heic-decoder-test PRIVATE heic-decoder)
  set(fixtures "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
  add_test(NAME heic-primary COMMAND heic-decoder-test primary "${fixtures}/primary.heic")
  add_test(NAME heic-nclx COMMAND heic-decoder-test nclx "${fixtures}/plain.heic")
  add_test(NAME heic-no-profile COMMAND heic-decoder-test no-profile "${fixtures}/no-profile.heic")
  add_test(NAME heic-missing COMMAND heic-decoder-test invalid "${fixtures}/missing.heic")
  add_test(NAME heic-malformed COMMAND heic-decoder-test invalid "${fixtures}/README.md")

  add_executable(heic-inspect src/heic-inspect.cpp)
  set_target_properties(heic-inspect PROPERTIES CXX_EXTENSIONS OFF)
  target_link_libraries(heic-inspect PRIVATE heic-decoder)
  function(add_inspect_test mode input)
    add_test(NAME heic-inspect-${mode} COMMAND "${CMAKE_COMMAND}"
      "-DINSPECTOR=$<TARGET_FILE:heic-inspect>" "-DINPUT=${fixtures}/${input}" "-DMODE=${mode}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check-heic-inspect.cmake")
  endfunction()
  add_inspect_test(summary primary.heic)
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
endif()
