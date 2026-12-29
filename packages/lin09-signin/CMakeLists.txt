# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.22)
project(lin09-signin VERSION 1.0 LANGUAGES CXX)

find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs6)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMQmlModule)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Qml Quick)
find_package(KF6 6.0 REQUIRED COMPONENTS Config CoreAddons)
find_package(KF6Screen REQUIRED)
find_package(LayerShellQt REQUIRED)
# only for its version number: the sign-in service belongs to the same release of Plasma
find_package(LibKWorkspace REQUIRED)
string(REGEX MATCH "^[0-9]+\\.[0-9]+" PLASMA_RELEASE "${LibKWorkspace_VERSION}")

remove_definitions(-DQT_NO_CAST_FROM_ASCII -DQT_NO_CAST_TO_ASCII -DQT_NO_CAST_FROM_BYTEARRAY -DQT_NO_FOREACH -DQT_NO_KEYWORDS -DQT_USE_QSTRINGBUILDER) # a builder in an "auto" variable can point to texts that are gone

add_subdirectory(module)
add_subdirectory(greeter)
install(DIRECTORY screens/ DESTINATION ${KDE_INSTALL_DATADIR}/plasma/shells/org.lin09.screens)
install(FILES system/lin09-screens.sh DESTINATION ${KDE_INSTALL_FULL_SYSCONFDIR}/xdg/plasma-workspace/env)
install(FILES system/10-lin09-plasma-shell.conf DESTINATION lib/systemd/user/plasma-.service.d)
install(FILES system/20-lin09-lock-screen.conf DESTINATION lib/systemd/user/plasma-kwin_wayland.service.d)
install(FILES system/org.kde.plasmashell.desktop DESTINATION ${KDE_INSTALL_DATADIR}/lin09/xdg/autostart)
install(PROGRAMS system/lin09-signin-accounts DESTINATION ${CMAKE_INSTALL_PREFIX}/libexec)
install(FILES system/lin09-signin.service system/lin09-signin.path DESTINATION lib/systemd/system)
install(FILES system/80-lin09-signin.preset DESTINATION lib/systemd/system-preset)
