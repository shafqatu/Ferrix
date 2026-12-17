# Install Ferrix: the window that puts Ferrix from the install stick onto this
# computer's disk (whole disk, or beside Windows), and Repair for a Ferrix that
# won't start. The disk work is ferrix-install-helper's (src/admin), through pkexec.
#   ferrix-install-system [--repair]
qt_add_executable(ferrix-install-system
    main.cpp
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
)
set_source_files_properties(Look.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
# The metal mark, from branding/ (as the board draws it at large sizes)
set(INSTALL_FERRIX_MARK "${CMAKE_SOURCE_DIR}/../branding/ferrix-mark-metal.svg")
set_source_files_properties(${INSTALL_FERRIX_MARK} PROPERTIES QT_RESOURCE_ALIAS ferrix-mark-metal.svg)
qt_add_qml_module(ferrix-install-system
    URI Ferrix.InstallFerrix
    VERSION 1.0
    QML_FILES
        Main.qml
        Look.qml
        Sidebar.qml
        Footer.qml
        Btn.qml
        Pill.qml
        Radio.qml
        IconBox.qml
        Tile.qml
        Hero.qml
        Deep.qml
        StepHeader.qml
        MarkPic.qml
        StickPic.qml
        SsdPic.qml
        LaptopPic.qml
        MokScreen.qml
        DiskBar.qml
        TopRounded.qml
        Digits.qml
        BeforePage.qml
        WherePage.qml
        SecureBootPage.qml
        InstallingPage.qml
        DonePage.qml
        RepairPage.qml
        CopyPage.qml
        ShrinkPage.qml
        FirstStartFrame.qml
        StickSteps.qml
        RestartPage.qml
    RESOURCES
        ${INSTALL_FERRIX_MARK}
    SOURCES
        setup.cpp setup.h
)
target_include_directories(ferrix-install-system PRIVATE ${CMAKE_SOURCE_DIR}/common ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ferrix-install-system PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus
    ferrixuiplugin
)
install(TARGETS ferrix-install-system RUNTIME DESTINATION bin)
install(FILES org.ferrix.InstallFerrix.desktop DESTINATION share/applications)
