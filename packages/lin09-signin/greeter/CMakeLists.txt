add_executable(lin09-greeter main.cpp greeter.cpp greeter.h)
qt_add_resources(lin09-greeter qml PREFIX / FILES Main.qml)
target_link_libraries(lin09-greeter PRIVATE Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick KF6::ConfigCore KF6::CoreAddons KF6::ScreenDpms LayerShellQt::Interface)
install(TARGETS lin09-greeter DESTINATION ${CMAKE_INSTALL_PREFIX}/libexec)

configure_file(lin09-greeter-start.in lin09-greeter-start @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/lin09-greeter-start DESTINATION ${CMAKE_INSTALL_PREFIX}/libexec)
install(FILES 10-lin09-greeter.conf DESTINATION lib/systemd/user/plasma-login.service.d)
