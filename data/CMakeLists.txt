# LICENSE

install (FILES "${CMAKE_SOURCE_DIR}/LICENSE" DESTINATION "${CMAKE_INSTALL_FULL_DATADIR}/licenses/ayatana-appindicator-sound")

# ayatana-appindicator-sound.desktop

configure_file ("ayatana-appindicator-sound.desktop.in" "${CMAKE_CURRENT_BINARY_DIR}/ayatana-appindicator-sound.desktop.intl" @ONLY)
intltool_merge_translations ("ayatana-appindicator-sound.desktop.intl" "ayatana-appindicator-sound.desktop" ALL UTF8)
install (FILES "${CMAKE_CURRENT_BINARY_DIR}/ayatana-appindicator-sound.desktop" DESTINATION "${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/autostart")

# org.ayatana.appindicator.sound.gschema.xml

add_schema ("org.ayatana.appindicator.sound.gschema.xml")

# org.ayatana.appindicator.sound.AccountsService.xml

install (FILES "org.ayatana.appindicator.sound.AccountsService.xml" DESTINATION "${CMAKE_INSTALL_FULL_DATADIR}/dbus-1/interfaces")
install (CODE "execute_process (COMMAND ${CMAKE_COMMAND} -E create_symlink ../../dbus-1/interfaces/org.ayatana.appindicator.sound.AccountsService.xml \"$ENV{DESTDIR}${CMAKE_INSTALL_FULL_DATADIR}/accountsservice/interfaces/org.ayatana.appindicator.sound.AccountsService.xml\")")

# org.ayatana.appindicator.sound.AccountsService.policy

install (FILES "org.ayatana.appindicator.sound.AccountsService.policy" DESTINATION "${CMAKE_INSTALL_FULL_DATADIR}/polkit-1/actions")

# 50-org.ayatana.appindicator.sound.AccountsService.rules

install (FILES "50-org.ayatana.appindicator.sound.AccountsService.rules" DESTINATION "${CMAKE_INSTALL_FULL_DATADIR}/polkit-1/rules.d")
