# The platform theme: KDE's, with "Open" and "Save As" windows of our own
add_library(lin09theme MODULE theme.cpp filedialog.cpp filedialog.h)
set_target_properties(lin09theme PROPERTIES OUTPUT_NAME lin09-theme)
target_link_libraries(lin09theme PRIVATE Qt6::Gui Qt6::GuiPrivate Qt6::DBus KF6::WindowSystem)
install(TARGETS lin09theme DESTINATION ${KDE_INSTALL_QTPLUGINDIR}/platformthemes)
