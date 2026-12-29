# The ring beside the pointer. KWin only loads effects that were built for exactly its version.
find_package(KWin REQUIRED)
add_library(lin09busy MODULE busy.cpp)
set_target_properties(lin09busy PROPERTIES OUTPUT_NAME lin09-busy)
target_link_libraries(lin09busy PRIVATE KWin::kwin KF6::ConfigCore KF6::ConfigGui KF6::CoreAddons)
install(TARGETS lin09busy DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/plugins)
