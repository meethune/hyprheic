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
endif()
