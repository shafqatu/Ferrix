# The professor's weekly report (CONTRACT.md): four lines on a Monday about last
# week on this computer, and the whole report for whoever wants it.
#
#   /usr/libexec/ferrix/ferrix-weekly   counts, as the person, a few times a day (ferrix-weekly.timer)
#   /usr/bin/ferrix-report              the report's windows
#
# The counting and the words (core/) and their QML side (client/) are in the
# shell (the Monday card, the professor) and Control Panel (his Mondays) too:
# the lists are FERRIX_REPORT_CORE and FERRIX_REPORT_CLIENT in sources.cmake.
find_package(Qt6 REQUIRED COMPONENTS DBus Test)
include(${CMAKE_CURRENT_SOURCE_DIR}/sources.cmake)

qt_add_executable(ferrix-weekly
    counter/main.cpp
    core/count.cpp core/count.h core/gather.cpp core/gather.h core/weekly.cpp core/weekly.h core/store.cpp core/store.h core/places.cpp core/places.h
    ${CMAKE_SOURCE_DIR}/netmonitor/lookup.cpp ${CMAKE_SOURCE_DIR}/netmonitor/lookup.h
)
qt_add_resources(ferrix-weekly "report_services" PREFIX "/netmonitor" BASE ${CMAKE_SOURCE_DIR}/netmonitor/data FILES ${CMAKE_SOURCE_DIR}/netmonitor/data/services.json)
target_include_directories(ferrix-weekly PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ferrix-weekly PRIVATE Qt6::Core Qt6::DBus Qt6::Network)
target_compile_options(ferrix-weekly PRIVATE -Wall -Wextra)
install(TARGETS ferrix-weekly RUNTIME DESTINATION libexec/ferrix)
install(FILES ferrix-weekly.service ferrix-weekly.timer DESTINATION lib/systemd/user)

qt_add_executable(ferrix-report
    window/main.cpp
    ${FERRIX_REPORT_CORE}
    ${CMAKE_SOURCE_DIR}/common/ferrixapp.cpp ${CMAKE_SOURCE_DIR}/common/ferrixapp.h
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/common/activation.cpp ${CMAKE_SOURCE_DIR}/common/activation.h ${CMAKE_SOURCE_DIR}/common/launchtoken.h
    ${CMAKE_SOURCE_DIR}/common/sysfacts.cpp ${CMAKE_SOURCE_DIR}/common/sysfacts.h
    ${CMAKE_SOURCE_DIR}/common/themeicon.cpp ${CMAKE_SOURCE_DIR}/common/themeicon.h
)
qt_add_resources(ferrix-report "report_services" PREFIX "/netmonitor" BASE ${CMAKE_SOURCE_DIR}/netmonitor/data FILES ${CMAKE_SOURCE_DIR}/netmonitor/data/services.json)
set_source_files_properties(window/WeekLook.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set(FERRIX_REPORT_QML Main WeekLook HeroCard PlainCard IconBox TwoLines LinkText AppPic PageBody HeadCard LookStrip Ribbons UsedCard FilesCard ComputerCard PlacesChart
                      ReportPage QuietPage LookPage WeeksPage HowPage)
foreach(qml IN LISTS FERRIX_REPORT_QML)
    set_source_files_properties(window/${qml}.qml PROPERTIES QT_RESOURCE_ALIAS ${qml}.qml)
    list(APPEND FERRIX_REPORT_QML_FILES window/${qml}.qml)
endforeach()
qt_add_qml_module(ferrix-report
    URI Ferrix.Report
    VERSION 1.0
    DEPENDENCIES QtQuick
    QML_FILES ${FERRIX_REPORT_QML_FILES}
    SOURCES window/reportapp.cpp window/reportapp.h ${FERRIX_REPORT_CLIENT}
)
target_include_directories(ferrix-report PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/window ${CMAKE_CURRENT_SOURCE_DIR}/core ${CMAKE_CURRENT_SOURCE_DIR}/client ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/language)
target_link_libraries(ferrix-report PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickPrivate Qt6::DBus Qt6::Network
    ferrixuiplugin
)
install(TARGETS ferrix-report RUNTIME DESTINATION bin)
install(FILES org.ferrix.WeeklyReport.desktop DESTINATION share/applications)

# Tests (not installed): make tests APP=report
qt_add_executable(ferrix-report-tests EXCLUDE_FROM_ALL
    tests/tst_report.cpp
    core/count.cpp core/count.h core/gather.cpp core/gather.h
    ${FERRIX_REPORT_CORE}
    ${CMAKE_SOURCE_DIR}/common/opener.cpp ${CMAKE_SOURCE_DIR}/common/opener.h
    ${CMAKE_SOURCE_DIR}/securityd/traffic.cpp ${CMAKE_SOURCE_DIR}/securityd/traffic.h
)
qt_add_resources(ferrix-report-tests "report_services" PREFIX "/netmonitor" BASE ${CMAKE_SOURCE_DIR}/netmonitor/data FILES ${CMAKE_SOURCE_DIR}/netmonitor/data/services.json)
target_include_directories(ferrix-report-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/securityd)
target_link_libraries(ferrix-report-tests PRIVATE Qt6::Core Qt6::DBus Qt6::Network Qt6::Test ferrixlanguagecore)
target_compile_options(ferrix-report-tests PRIVATE -Wall -Wextra)
