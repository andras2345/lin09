find_package(PlasmaActivities REQUIRED)
find_package(PlasmaActivitiesStats REQUIRED)
find_package(LayerShellQt REQUIRED)
find_package(Plasma REQUIRED)
find_package(PlasmaQuick REQUIRED)
ecm_add_qml_module(lin09aeroqml URI "org.lin09.aero" VERSION 1.0 GENERATE_PLUGIN_SOURCE
    SOURCES desktopmenus.cpp desktopmenus.h gadgetdata.cpp gadgetdata.h gadgets.cpp gadgets.h glassitem.cpp glassitem.h openwith.cpp openwith.h removabledrives.cpp removabledrives.h shellhelper.cpp shellhelper.h smartlauncherbackend.cpp smartlauncherbackend.h smartlauncheritem.cpp smartlauncheritem.h taskshortcuts.cpp taskshortcuts.h
    QML_FILES AeroPopup.qml ChoicePreview.qml GadgetOptions.qml GadgetTools.qml GlassButton.qml GlowLabel.qml MenuLine.qml VolumeSlider.qml)
qt6_generate_wayland_protocol_client_sources(lin09aeroqml PRIVATE_CODE FILES ${PLASMA_WAYLAND_PROTOCOLS_DIR}/plasma-shell.xml)
target_link_libraries(lin09aeroqml PRIVATE lin09glass Qt6::GuiPrivate Qt6::Network Qt6::WaylandClient Qt6::Quick Qt6::Qml Qt6::DBus Qt6::Widgets KF6::ConfigCore KF6::ConfigGui KF6::CoreAddons KF6::WindowSystem KF6::Service KF6::KIOCore KF6::KIOGui KF6::KIOWidgets KF6::KIOFileWidgets KF6::IconThemes KF6::GlobalAccel
    Plasma::Activities Plasma::ActivitiesStats LayerShellQt::Interface Plasma::Plasma Plasma::PlasmaQuick KF6::Solid)
ecm_finalize_qml_module(lin09aeroqml)
