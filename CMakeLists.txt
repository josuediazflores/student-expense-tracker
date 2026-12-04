cmake_minimum_required(VERSION 3.16)

project(StudentExpenseTracker)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# Qt6::Sql gives you QSqlDatabase/QSqlQuery, backed by SQLite.
find_package(Qt6 COMPONENTS Core Widgets Sql Network REQUIRED)

# Each MVC layer is its own target, so a Model or Controller that touches a
# Widgets symbol fails to link instead of quietly depending on the GUI.
add_library(budget_model STATIC src/BudgetModel.cpp src/DecimalCents.cpp)
target_sources(budget_model PRIVATE src/CategoryRules.cpp)
target_sources(budget_model PRIVATE src/DiningPoints.cpp src/DiningPresets.cpp)
target_include_directories(budget_model PUBLIC src)
target_link_libraries(budget_model PUBLIC Qt6::Core)

# Saves the model to SQLite. It sits beside the Model, so the Model never links Qt6::Sql.
add_library(budget_store STATIC src/BudgetStore.cpp)
target_link_libraries(budget_store PUBLIC budget_model Qt6::Core Qt6::Sql)

add_library(budget_controller STATIC src/BudgetController.cpp src/SpendingReport.cpp)
target_link_libraries(budget_controller PUBLIC budget_model budget_store Qt6::Core)
target_sources(budget_controller PRIVATE src/BudgetSummary.cpp)
target_sources(budget_controller PRIVATE src/BudgetDecisions.cpp)

# The GUI application.
# Painted chart widgets, shared by the pages and tested on their own.
add_library(budget_charts STATIC src/view/Charts.cpp src/view/ChartCarousel.cpp)
target_include_directories(budget_charts PUBLIC src/view)
target_link_libraries(budget_charts PUBLIC Qt6::Widgets)
target_sources(budget_charts PRIVATE src/view/SpendingWidgets.cpp)
target_sources(budget_charts PRIVATE src/view/DecisionSheet.cpp src/view/ImportSheet.cpp)
# The in-app question sheet and the rounded pop-up windows and calendar.
target_sources(budget_charts PRIVATE src/view/AskSheet.cpp src/view/RoundedPopups.cpp)
# The decision sheet shows BudgetDisplay.h's prompt, which lives in src.
target_include_directories(budget_charts PUBLIC src)

add_executable(app src/main.cpp src/BudgetView.cpp src/view/Theme.cpp src/view/HomePage.cpp
    src/view/BudgetsPage.cpp src/view/TransactionsPage.cpp src/view/ExpenseSheet.cpp
    src/view/SpendingPage.cpp src/ui.qrc)
target_sources(app PRIVATE src/view/TransactionDetailPage.cpp src/view/RulesPage.cpp)
target_sources(app PRIVATE src/view/MonthSetupSheet.cpp)
target_sources(app PRIVATE src/view/DiningPage.cpp src/view/DiningSheets.cpp)
target_sources(app PRIVATE src/view/SubscriptionSheet.cpp)
target_link_libraries(app PRIVATE budget_controller budget_charts Qt6::Widgets)

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    enable_language(OBJCXX)
    find_library(APPKIT_FRAMEWORK AppKit)
    target_sources(app PRIVATE src/MacAccessibility.mm)
    target_link_libraries(app PRIVATE "${APPKIT_FRAMEWORK}")

    set(app_name "SCU Student Budget")
    set_target_properties(app PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME "${app_name}"
        MACOSX_BUNDLE_BUNDLE_NAME "${app_name}"
        MACOSX_BUNDLE_GUI_IDENTIFIER edu.scu.studentbudget.local
    )

    # Keep the original command-line entry point alongside the Mac app.
    add_custom_command(TARGET app POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E create_symlink
            "${app_name}.app/Contents/MacOS/$<TARGET_FILE_NAME:app>"
            "$<TARGET_BUNDLE_DIR:app>/../app"
        VERBATIM
    )
endif()

include(CTest)
if(BUILD_TESTING)
    # Teammates can add test files without defining another main().
    file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
    add_executable(test_build ${TEST_SOURCES})
    target_link_libraries(test_build PRIVATE budget_controller Qt6::Core Qt6::Sql)
    target_include_directories(test_build PRIVATE tests)
    add_test(NAME test_build COMMAND test_build)
    # Widget tests live in tests/view so the Core-only test_build above never links Widgets.
    file(GLOB VIEW_TEST_SOURCES CONFIGURE_DEPENDS tests/view/*.cpp)
    add_executable(view_tests ${VIEW_TEST_SOURCES})
    target_link_libraries(view_tests PRIVATE budget_charts Qt6::Widgets)
    target_include_directories(view_tests PRIVATE tests)
    add_test(NAME view_tests COMMAND view_tests)
    # No window server is needed: the tests render offscreen.
    set_tests_properties(view_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_test(NAME layering
             COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                     -P ${CMAKE_SOURCE_DIR}/tests/CheckLayering.cmake)
endif()

if(BUILD_TESTING)
    # The palette test compares the view's category list with the model's.
    target_link_libraries(view_tests PRIVATE budget_model)
endif()
target_sources(budget_charts PRIVATE src/view/HomeCharts.cpp)
target_sources(budget_controller PRIVATE src/HomeScreen.cpp)
target_sources(budget_model PRIVATE src/Subscriptions.cpp src/CsvImport.cpp)
target_sources(budget_controller PRIVATE src/BudgetAlerts.cpp)
target_sources(app PRIVATE src/view/AlertBanner.cpp)
# The AI spending plan: the request and reply rules, and the Claude API client. Only this
# library and plaid_client link Qt6::Network.
add_library(budget_ai STATIC src/SpendingAdvisor.cpp src/AnthropicClient.cpp)
target_include_directories(budget_ai PUBLIC src)
target_link_libraries(budget_ai PUBLIC Qt6::Core Qt6::Network)
target_link_libraries(budget_controller PUBLIC budget_ai)
target_link_libraries(budget_charts PUBLIC budget_ai)
target_sources(budget_charts PRIVATE src/view/SpendingPlanSheet.cpp)

# Bank import through the Plaid sandbox. plaid_client is the only target that uses the network.
add_library(plaid_client STATIC src/PlaidClient.cpp)
target_include_directories(plaid_client PUBLIC src)
target_link_libraries(plaid_client PUBLIC Qt6::Core Qt6::Network)
target_sources(budget_model PRIVATE src/PlaidImport.cpp)
target_sources(budget_charts PRIVATE src/view/PlaidSheets.cpp)
target_link_libraries(app PRIVATE plaid_client)
if(BUILD_TESTING)
    target_link_libraries(test_build PRIVATE plaid_client)
    target_link_libraries(view_tests PRIVATE plaid_client budget_controller)
endif()

if(BUILD_TESTING)
    # End-to-end tests open the real main window in-process, so they compile every source of
    # the app target except main.cpp (which would add a second main()).
    find_package(Qt6 COMPONENTS Test REQUIRED)
    file(GLOB E2E_SOURCES CONFIGURE_DEPENDS tests/e2e/*.cpp)
    if(E2E_SOURCES)
        add_executable(e2e_tests ${E2E_SOURCES})
        target_link_libraries(e2e_tests PRIVATE budget_controller budget_charts Qt6::Widgets Qt6::Test)
        target_include_directories(e2e_tests PRIVATE src src/view tests)
        if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
            target_link_libraries(e2e_tests PRIVATE "${APPKIT_FRAMEWORK}")
        endif()
        # Later lines of this file keep adding sources and libraries to app, so copy both once
        # the whole file has been processed.
        function(e2e_add_app_sources)
            get_target_property(app_sources app SOURCES)
            list(FILTER app_sources EXCLUDE REGEX "(^|/)main\\.cpp$")
            target_sources(e2e_tests PRIVATE ${app_sources})
            get_target_property(app_libs app LINK_LIBRARIES)
            if(app_libs)
                target_link_libraries(e2e_tests PRIVATE ${app_libs})
            endif()
        endfunction()
        cmake_language(DEFER CALL e2e_add_app_sources)
        add_test(NAME e2e_tests COMMAND e2e_tests)
        set_tests_properties(e2e_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()

if(BUILD_TESTING)
    # Page view tests need a real BudgetView, which only the app target compiles (tests/e2e is the e2e suite).
    file(GLOB PAGE_VIEW_SOURCES CONFIGURE_DEPENDS tests/page_view/*.cpp)
    if(PAGE_VIEW_SOURCES)
        add_executable(page_view_tests ${PAGE_VIEW_SOURCES})
        target_link_libraries(page_view_tests PRIVATE budget_controller budget_charts Qt6::Widgets)
        target_include_directories(page_view_tests PRIVATE src src/view tests)
        if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
            target_link_libraries(page_view_tests PRIVATE "${APPKIT_FRAMEWORK}")
        endif()
        # app keeps gaining sources and libraries above, so copy both once the file is processed.
        function(page_view_add_app_sources)
            get_target_property(app_sources app SOURCES)
            list(FILTER app_sources EXCLUDE REGEX "(^|/)main\\.cpp$")
            target_sources(page_view_tests PRIVATE ${app_sources})
            get_target_property(app_libs app LINK_LIBRARIES)
            if(app_libs)
                target_link_libraries(page_view_tests PRIVATE ${app_libs})
            endif()
        endfunction()
        cmake_language(DEFER CALL page_view_add_app_sources)
        add_test(NAME page_view_tests COMMAND page_view_tests)
        set_tests_properties(page_view_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()
