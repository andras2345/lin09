# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.22)
project(lin09-aero VERSION 1.0 LANGUAGES C CXX)

find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs6)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMQmlModule)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui GuiPrivate Widgets DBus Network Qml Quick WaylandClient)
find_package(KF6 6.0 REQUIRED COMPONENTS Config CoreAddons ColorScheme GuiAddons IconThemes WindowSystem KIO Service GlobalAccel Solid)
find_package(PlasmaWaylandProtocols REQUIRED)
find_package(KDecoration3 REQUIRED)

remove_definitions(-DQT_NO_CAST_FROM_ASCII -DQT_NO_CAST_TO_ASCII -DQT_NO_CAST_FROM_BYTEARRAY -DQT_NO_FOREACH -DQT_NO_KEYWORDS -DQT_USE_QSTRINGBUILDER) # a builder in an "auto" variable can point to texts that are gone

add_subdirectory(src)
