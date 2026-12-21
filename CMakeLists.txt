cmake_minimum_required (VERSION 3.20)
project (ayatana-appindicator-sound VERSION 2026.12.14 LANGUAGES C)

if (CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set (CMAKE_INSTALL_PREFIX "/usr" CACHE PATH "..." FORCE)
endif (CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)

add_compile_options (-Wall)

if (NOT CMAKE_BUILD_TYPE)
    set (CMAKE_BUILD_TYPE "Release")
elseif (CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_options (-Wextra -Wpedantic -Werror)
endif ()

set (CMAKE_INCLUDE_CURRENT_DIR ON)

include (GNUInstallDirs)
find_package (PkgConfig REQUIRED)
find_package (GSettings REQUIRED)
find_package (Intltool REQUIRED)
pkg_check_modules (PROJECT REQUIRED IMPORTED_TARGET GLOBAL glib-2.0 gio-2.0 gio-unix-2.0 libnotify libpulse libpulse-mainloop-glib ayatana-appindicator-glib libayatana-common)

add_subdirectory (data)
add_subdirectory (src)
add_subdirectory (po)

if (CMAKE_BUILD_TYPE STREQUAL "Debug")
    include (CTest)
    find_program (GLIB_COMPILE_SCHEMAS glib-compile-schemas REQUIRED)
    add_subdirectory (tests)
endif ()
