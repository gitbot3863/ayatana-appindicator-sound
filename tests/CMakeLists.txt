# gschemas.compiled

add_custom_command (
    OUTPUT gschemas.compiled
    DEPENDS "${CMAKE_SOURCE_DIR}/data/org.ayatana.appindicator.sound.gschema.xml" "${CMAKE_CURRENT_SOURCE_DIR}/schemas/org.mate.sound.gschema.xml" "${CMAKE_CURRENT_SOURCE_DIR}/schemas/com.solus-project.budgie-raven.gschema.xml"
    COMMAND mkdir -p "${CMAKE_CURRENT_BINARY_DIR}/gsettings-schemas/glib-2.0/schemas"
    COMMAND cp -f "${CMAKE_SOURCE_DIR}/data/org.ayatana.appindicator.sound.gschema.xml" "${CMAKE_CURRENT_SOURCE_DIR}/schemas/org.mate.sound.gschema.xml" "${CMAKE_CURRENT_SOURCE_DIR}/schemas/com.solus-project.budgie-raven.gschema.xml" "${CMAKE_CURRENT_BINARY_DIR}/gsettings-schemas/glib-2.0/schemas"
    COMMAND ${GLIB_COMPILE_SCHEMAS} "${CMAKE_CURRENT_BINARY_DIR}/gsettings-schemas/glib-2.0/schemas"
)

set_directory_properties (PROPERTIES ADDITIONAL_MAKE_CLEAN_FILES gschemas.compiled)
set_source_files_properties (gschemas.compiled PROPERTIES GENERATED TRUE)
add_custom_target (gschemas-compiled ALL DEPENDS gschemas.compiled)

# name-watch-test

add_executable (name-watch-test name-watch-test.c ${CMAKE_SOURCE_DIR}/src/bus-watch-namespace.c)
target_include_directories (name-watch-test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_options (name-watch-test PRIVATE -no-pie)
target_link_libraries (name-watch-test PRIVATE PkgConfig::PROJECT)
add_test (NAME name-watch-test COMMAND name-watch-test)

# options-test

add_executable (options-test options-test.c ${CMAKE_SOURCE_DIR}/src/options.c)
target_compile_definitions (options-test PRIVATE SCHEMA_DIR="${CMAKE_CURRENT_BINARY_DIR}/gsettings-schemas/glib-2.0/schemas")
target_include_directories (options-test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_options (options-test PRIVATE -no-pie)
target_link_libraries (options-test PRIVATE PkgConfig::PROJECT m)
add_dependencies (options-test gschemas-compiled)
add_test (NAME options-test COMMAND options-test)

# volume-control-test

set (
    SOURCES
    volume-control-test.c
    pulseaudio-mock.c
    ${CMAKE_SOURCE_DIR}/src/accounts-service-access.c
    ${CMAKE_SOURCE_DIR}/src/options.c
    ${CMAKE_SOURCE_DIR}/src/volume-control.c
    ${CMAKE_SOURCE_DIR}/src/volume-control-pulse.c
)

add_executable (volume-control-test ${SOURCES})
target_include_directories (volume-control-test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_options (volume-control-test PRIVATE -no-pie -Wl,--wrap=pa_context_new_with_proplist -Wl,--wrap=pa_context_connect -Wl,--wrap=pa_context_set_state_callback -Wl,--wrap=pa_context_set_subscribe_callback -Wl,--wrap=pa_context_get_state -Wl,--wrap=pa_context_get_server_info -Wl,--wrap=pa_context_get_sink_info_by_name -Wl,--wrap=pa_context_get_source_info_by_name -Wl,--wrap=pa_context_subscribe -Wl,--wrap=pa_proplist_new -Wl,--wrap=pa_proplist_free)
target_link_libraries (volume-control-test PRIVATE PkgConfig::PROJECT m)
add_test (NAME volume-control-test COMMAND volume-control-test)

# indicator-test

set (
    SOURCES
    indicator-test.c
    notifications-mock.c
    test-dbus.c
    volume-control-mock.c
    volume-warning-mock.c
    ${CMAKE_SOURCE_DIR}/src/accounts-service-access.c
    ${CMAKE_SOURCE_DIR}/src/bus-watch-namespace.c
    ${CMAKE_SOURCE_DIR}/src/media-player.c
    ${CMAKE_SOURCE_DIR}/src/media-player-list.c
    ${CMAKE_SOURCE_DIR}/src/media-player-mpris.c
    ${CMAKE_SOURCE_DIR}/src/notification.c
    ${CMAKE_SOURCE_DIR}/src/options.c
    ${CMAKE_SOURCE_DIR}/src/indicator.c
    ${CMAKE_SOURCE_DIR}/src/volume-control.c
    ${CMAKE_SOURCE_DIR}/src/volume-control-pulse.c
    ${CMAKE_SOURCE_DIR}/src/volume-warning.c
    ${CMAKE_SOURCE_DIR}/src/volume-warning-pulse.c
)

add_executable (indicator-test ${SOURCES})
target_include_directories (indicator-test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_options (indicator-test PRIVATE -no-pie)
target_link_libraries (indicator-test PRIVATE PkgConfig::PROJECT m)
add_test (NAME indicator-test COMMAND indicator-test)

# notifications-test

set (
    SOURCES
    notifications-test.c
    notifications-mock.c
    test-dbus.c
    volume-control-mock.c
    volume-warning-mock.c
    ${CMAKE_SOURCE_DIR}/src/accounts-service-access.c
    ${CMAKE_SOURCE_DIR}/src/bus-watch-namespace.c
    ${CMAKE_SOURCE_DIR}/src/media-player.c
    ${CMAKE_SOURCE_DIR}/src/media-player-list.c
    ${CMAKE_SOURCE_DIR}/src/media-player-mpris.c
    ${CMAKE_SOURCE_DIR}/src/notification.c
    ${CMAKE_SOURCE_DIR}/src/options.c
    ${CMAKE_SOURCE_DIR}/src/indicator.c
    ${CMAKE_SOURCE_DIR}/src/volume-control.c
    ${CMAKE_SOURCE_DIR}/src/volume-control-pulse.c
    ${CMAKE_SOURCE_DIR}/src/volume-warning.c
    ${CMAKE_SOURCE_DIR}/src/volume-warning-pulse.c
)

add_executable (notifications-test ${SOURCES})
target_compile_definitions (notifications-test PRIVATE SCHEMA_DIR="${CMAKE_CURRENT_BINARY_DIR}/gsettings-schemas/glib-2.0/schemas")
target_include_directories (notifications-test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_options (notifications-test PRIVATE -no-pie)
target_link_libraries (notifications-test PRIVATE PkgConfig::PROJECT m)
add_dependencies (notifications-test gschemas-compiled)
add_test (NAME notifications-test COMMAND notifications-test)

# volume-warning-test

set (
    SOURCES
    volume-warning-test.c
    notifications-mock.c
    test-dbus.c
    volume-warning-mock.c
    ${CMAKE_SOURCE_DIR}/src/bus-watch-namespace.c
    ${CMAKE_SOURCE_DIR}/src/notification.c
    ${CMAKE_SOURCE_DIR}/src/options.c
    ${CMAKE_SOURCE_DIR}/src/volume-warning.c
)

add_executable (volume-warning-test ${SOURCES})
target_compile_definitions (volume-warning-test PRIVATE SCHEMA_DIR="${CMAKE_CURRENT_BINARY_DIR}/gsettings-schemas/glib-2.0/schemas")
target_include_directories (volume-warning-test PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_options (volume-warning-test PRIVATE -no-pie)
target_link_libraries (volume-warning-test PRIVATE PkgConfig::PROJECT m)
add_dependencies (volume-warning-test gschemas-compiled)
add_test (NAME volume-warning-test COMMAND volume-warning-test)
