ecm_add_qml_module(lin09signin URI "org.lin09.signin" VERSION 1.0 GENERATE_PLUGIN_SOURCE
    SOURCES access.cpp access.h
    QML_FILES ArrowButton.qml Backdrop.qml CornerButton.qml PowerButton.qml PushButton.qml SignInMenu.qml SignInScreen.qml SignInText.qml TextBox.qml UserPicture.qml Wordmark.qml Working.qml
    RESOURCES access.svg arrow.svg error.svg power.svg ring.png warning.svg wordmark.svg)
target_link_libraries(lin09signin PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick KF6::ConfigCore KF6::CoreAddons)
ecm_finalize_qml_module(lin09signin)
