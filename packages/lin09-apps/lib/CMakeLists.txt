# What Lin09's apps share: windows with glass at the top, address bar, ribbon, dialogs
add_library(lin09ui SHARED app.cpp window.cpp widgets.cpp ribbon.cpp dialogs.cpp rundialog.cpp admin.cpp accounts.cpp userfolders.cpp system.cpp packages.cpp sound.cpp firewall.cpp wizard.cpp propertysheet.cpp fonts.cpp wine.cpp windowsfile.cpp codecs.cpp again.cpp)
qt6_generate_wayland_protocol_client_sources(lin09ui PRIVATE_CODE FILES ${PLASMA_WAYLAND_PROTOCOLS_DIR}/appmenu.xml
    ${WaylandProtocols_DATADIR}/stable/xdg-shell/xdg-shell.xml ${WaylandProtocols_DATADIR}/staging/xdg-toplevel-tag/xdg-toplevel-tag-v1.xml)
set_target_properties(lin09ui PROPERTIES VERSION 1.0 SOVERSION 1)
target_include_directories(lin09ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(lin09ui PUBLIC Qt6::Widgets Qt6::DBus Lin09::lin09glass KF6::ConfigCore KF6::ConfigGui KF6::CoreAddons KF6::GuiAddons
    PRIVATE Qt6::GuiPrivate Qt6::WaylandClient Qt6::Svg KF6::DBusAddons KF6::WindowSystem KF6::IconThemes KF6::Service KF6::KIOCore KF6::KIOGui PK::packagekitqt6 PkgConfig::Canberra ICU::i18n ICU::uc)
install(TARGETS lin09ui LIBRARY DESTINATION ${KDE_INSTALL_LIBDIR} NAMELINK_SKIP)
install(PROGRAMS lin09-asadmin DESTINATION ${CMAKE_INSTALL_PREFIX}/libexec) # the policy file and admin.cpp name this place
install(FILES org.lin09.asadmin.policy org.lin09.services.policy DESTINATION ${KDE_INSTALL_DATADIR}/polkit-1/actions)
