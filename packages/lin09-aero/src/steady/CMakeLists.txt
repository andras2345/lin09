# Keeps the glass of the windows steady. KWin only loads effects that were built for exactly its version.
find_package(KWin REQUIRED)
add_library(lin09steady MODULE steady.cpp)
set_target_properties(lin09steady PROPERTIES OUTPUT_NAME lin09-steady)
target_link_libraries(lin09steady PRIVATE KWin::kwin KF6::CoreAddons)
install(TARGETS lin09steady DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/plugins)
