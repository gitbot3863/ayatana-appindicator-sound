set (
    SOURCES
    media-player.c
    media-player-mpris.c
    media-player-list.c
    volume-control.c
    volume-control-pulse.c
    volume-warning.c
    volume-warning-pulse.c
    accounts-service-access.c
    bus-watch-namespace.c
    notification.c
    options.c
    indicator.c
    main.c
)

add_executable (${CMAKE_PROJECT_NAME} ${SOURCES})
target_compile_definitions (${CMAKE_PROJECT_NAME} PRIVATE G_LOG_DOMAIN="${CMAKE_PROJECT_NAME}" LOCALEDIR="${CMAKE_INSTALL_FULL_LOCALEDIR}" GETTEXT_PACKAGE="${CMAKE_PROJECT_NAME}")
target_link_libraries (${CMAKE_PROJECT_NAME} PRIVATE PkgConfig::PROJECT)
install (TARGETS ${CMAKE_PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_FULL_BINDIR})
