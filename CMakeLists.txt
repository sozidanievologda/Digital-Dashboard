cmake_minimum_required(VERSION 3.21)

project(DigitalDashboard VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS
    Core
    Gui
    Quick
    QuickControls2
    Network
    Sql
    Concurrent
    Widgets
)

qt_standard_project_setup(REQUIRES 6.8)
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

set(DIGITAL_DASHBOARD_CORE_SOURCES
    src/types.h
    src/appsettings.h
    src/appsettings.cpp
    src/logging.h
    src/logging.cpp
    src/database.h
    src/database.cpp
    src/crmclient.h
    src/crmclient.cpp
    src/syncengine.h
    src/syncengine.cpp
    src/syncservice.h
    src/syncservice.cpp
    src/models.h
    src/models.cpp
    src/searchutils.h
    src/searchutils.cpp
    src/historyservice.h
    src/historyservice.cpp
    src/csvexporter.h
    src/csvexporter.cpp
    src/controller.h
    src/controller.cpp
)

qt_add_executable(digital-dashboard
    src/main.cpp
    ${DIGITAL_DASHBOARD_CORE_SOURCES}
)

add_executable(digital-dashboard-mcp
    src/mcp_main.cpp
    ${DIGITAL_DASHBOARD_CORE_SOURCES}
)

target_link_libraries(digital-dashboard-mcp PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Sql
    Qt6::Concurrent
)

if(WIN32)
    set(DIGITAL_DASHBOARD_ICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/app.ico")
    configure_file(packaging/app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)
    target_sources(digital-dashboard PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/app.rc" PROPERTIES LANGUAGE RC)
    set_target_properties(digital-dashboard PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(digital-dashboard
    URI DigitalDashboard
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/AppButton.qml
        qml/AppComboBox.qml
        qml/AppTextField.qml
        qml/Card.qml
        qml/CommandPalette.qml
        qml/ConfirmDialog.qml
        qml/DateField.qml
        qml/NotificationCenter.qml
        qml/ParticipantEditor.qml
        qml/ParticipantTable.qml
        qml/ParticipantDetailPanel.qml
        qml/ParticipantFiltersPopup.qml
        qml/ParticipantColumnsPopup.qml
        qml/ParticipantViewsPopup.qml
        qml/ParticipantCrmTagsPopup.qml
        qml/ParticipantTagPopup.qml
        qml/ParticipantDialogs.qml
        qml/PillButton.qml
        qml/StatCard.qml
        qml/VolunteerStatCard.qml
        qml/StatusChip.qml
        qml/Sidebar.qml
        qml/Toast.qml
        qml/LineChart.qml
        qml/BarChart.qml
        qml/DashboardPage.qml
        qml/ParticipantsPage.qml
        qml/SettingsPage.qml
    RESOURCES
        qml/assets/dashboard.png
        qml/assets/participants.png
        qml/assets/settings.png
        qml/assets/refresh.png
        qml/assets/search.png
        qml/assets/download.png
        qml/assets/plus.png
        qml/assets/close.png
        qml/assets/logo.png
)

target_link_libraries(digital-dashboard PRIVATE
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Network
    Qt6::Sql
    Qt6::Concurrent
    Qt6::Widgets
)

install(TARGETS digital-dashboard digital-dashboard-mcp
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(UNIX AND NOT APPLE)
    install(FILES packaging/digital-dashboard.desktop
        DESTINATION share/applications)
    install(FILES packaging/digital-dashboard.png
        DESTINATION share/icons/hicolor/256x256/apps)
endif()

if(WIN32)
    qt_generate_deploy_app_script(
        TARGET digital-dashboard
        OUTPUT_SCRIPT deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR
    )
    install(SCRIPT ${deploy_script})
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME mcp_integration
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mcp.py
                    --binary $<TARGET_FILE:digital-dashboard-mcp>)
        set_tests_properties(mcp_integration PROPERTIES TIMEOUT 300)
    else()
        message(WARNING "Python 3 not found: MCP integration tests are disabled")
    endif()
endif()
