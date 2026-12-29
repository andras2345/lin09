# The notification area: KDE's engine for the signs of programs, with the QML files of the package org.lin09.tray
find_package(Plasma REQUIRED)
add_library(lin09tray MODULE tray.cpp)
set_target_properties(lin09tray PROPERTIES OUTPUT_NAME org.lin09.tray)
target_link_libraries(lin09tray PRIVATE KF6::CoreAddons Plasma::Plasma)
install(TARGETS lin09tray DESTINATION ${KDE_INSTALL_PLUGINDIR}/plasma/applets)
