# Welcome: the first start. greetd runs it instead of the login screen while
# nobody has an account on this computer yet (system/): Welcome, Language &
# region, Your account, Security level, Recovery key, Look, Your web browser,
# Privacy, AI assistant, Done. On the install stick it asks first: install
# (Install Ferrix runs inside it, --stick), try (a guest desktop) or keep
# Ferrix on the stick (the steps above).
# Its root side is admin's ferrix-welcome-helper (and ferrix-disk-helper).
#   ferrix-welcome [--demo] [--step NAME] [--disk encrypted|plain] [--size WxH]
qt_add_executable(ferrix-welcome
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
)

# Shared, as they are: Install Ferrix's pieces (the same family of screens,
# the board's install and update tokens: Look), Control Panel's world map and
# picker, and its Language & Region and keyboard readers; the login screen's
# greetd client, to log the new person in.
set(WELCOME_INSTALLER ${CMAKE_SOURCE_DIR}/install-ferrix)
set(WELCOME_CP ${CMAKE_SOURCE_DIR}/controlpanel)
set(WELCOME_SHARED)
foreach(name Look Btn Footer Pill Radio IconBox Tile Hero Deep StepHeader MarkPic TopRounded
             # The first-start screen's frame and the stick's steps, shared with Install Ferrix --stick
             FirstStartFrame StickSteps)
    set_source_files_properties(${WELCOME_INSTALLER}/${name}.qml PROPERTIES QT_RESOURCE_ALIAS ${name}.qml)
    list(APPEND WELCOME_SHARED ${WELCOME_INSTALLER}/${name}.qml)
endforeach()
set_source_files_properties(${WELCOME_INSTALLER}/Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(name WorldMapView.qml PickerPopup.qml WorldMap.js Paint.js
             # The AI assistant's step: Control Panel's walls picture, examples and colours
             AiWalls.qml AiAsks.qml AiPaint.js)
    set_source_files_properties(${WELCOME_CP}/${name} PROPERTIES QT_RESOURCE_ALIAS ${name})
    list(APPEND WELCOME_SHARED ${WELCOME_CP}/${name})
endforeach()
set(WELCOME_MARK "${CMAKE_SOURCE_DIR}/../branding/ferrix-mark-metal.svg")
set_source_files_properties(${WELCOME_MARK} PROPERTIES QT_RESOURCE_ALIAS ferrix-mark-metal.svg)

qt_add_qml_module(ferrix-welcome
    URI Ferrix.Welcome
    VERSION 1.0
    QML_FILES
        Main.qml
        Sidebar.qml
        Check.qml
        ThemePic.qml
        KeyboardPic.qml
        WelcomePage.qml
        RegionPage.qml
        AccountPage.qml
        SecurityPage.qml
        KeyPage.qml
        LookPage.qml
        PrivacyPage.qml
        BrowserPage.qml
        BrowserTile.qml
        ChoicePage.qml
        StickLanguagePage.qml
        AssistantPage.qml
        DonePage.qml
        ${WELCOME_SHARED}
    RESOURCES
        ${WELCOME_MARK}
    SOURCES
        welcome.cpp welcome.h
        cpappshim.cpp
        ${WELCOME_CP}/region.cpp ${WELCOME_CP}/region.h
        ${WELCOME_CP}/inputsettings.cpp ${WELCOME_CP}/inputsettings.h
        # The AI service (Ai): the models that fit this computer, for step 8
        ${CMAKE_SOURCE_DIR}/common/aiclient.cpp ${CMAKE_SOURCE_DIR}/common/aiclient.h
        ${CMAKE_SOURCE_DIR}/greeter/greeter.cpp ${CMAKE_SOURCE_DIR}/greeter/greeter.h
)
target_include_directories(ferrix-welcome PRIVATE
    ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR} ${WELCOME_CP} ${CMAKE_SOURCE_DIR}/greeter)
target_link_libraries(ferrix-welcome PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus
    ferrixuiplugin
)
install(TARGETS ferrix-welcome RUNTIME DESTINATION bin)

# Running it at the first start: greetd's start picks Welcome's configuration
# while nobody has an account; Welcome runs in cage as ferrix-welcome
install(PROGRAMS system/ferrix-welcome-session DESTINATION bin)
install(PROGRAMS system/ferrix-greetd-start DESTINATION libexec/ferrix)
install(FILES system/ferrix-carried.service DESTINATION lib/systemd/system)
install(FILES system/greetd.toml DESTINATION share/ferrix/welcome)
install(FILES system/greetd-ferrix-welcome.conf DESTINATION lib/systemd/system/greetd.service.d RENAME ferrix-welcome.conf)
install(FILES system/ferrix-welcome.sysusers DESTINATION lib/sysusers.d RENAME ferrix-welcome.conf)
install(FILES system/ferrix-welcome.tmpfiles DESTINATION lib/tmpfiles.d RENAME ferrix-welcome.conf)
