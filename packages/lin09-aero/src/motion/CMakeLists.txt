# How windows open, close and move. KWin only loads effects that were built for exactly its version.
find_package(KWin REQUIRED)
add_library(lin09motion MODULE motion.cpp)
set_target_properties(lin09motion PROPERTIES OUTPUT_NAME lin09-motion)
target_link_libraries(lin09motion PRIVATE KWin::kwin KF6::CoreAddons)
install(TARGETS lin09motion DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/plugins)
