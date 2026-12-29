add_library(lin09decoration MODULE aerodecoration.cpp aerodecoration.h)
set_target_properties(lin09decoration PROPERTIES OUTPUT_NAME org.lin09.aero)
target_link_libraries(lin09decoration PRIVATE lin09glass Qt6::DBus KF6::CoreAddons KF6::ConfigCore KDecoration3::KDecoration)
install(TARGETS lin09decoration DESTINATION ${KDE_INSTALL_PLUGINDIR}/org.kde.kdecoration3)
