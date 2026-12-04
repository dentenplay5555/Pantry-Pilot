find_package(Qt6 6.4 QUIET COMPONENTS Quick QuickControls2 Concurrent Network Test)
if(NOT Qt6_FOUND)
    message(STATUS "Qt 6 not found: GUI disabled")
    return()
endif()
qt_standard_project_setup()
if(COMMAND qt_policy)  # Qt >= 6.5: คง prefix qrc:/<URI>/ แบบเดิม (main.cpp โหลดจาก path นี้)
    qt_policy(SET QTP0001 OLD)
endif()

qt_add_library(pantry_gui_backend STATIC backend.cpp backend.h)
target_include_directories(pantry_gui_backend PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pantry_gui_backend PUBLIC pantry_core Qt6::Core Qt6::Gui Qt6::Network Qt6::Concurrent)

qt_add_executable(pantry_gui main.cpp)
qt_add_qml_module(pantry_gui
    URI PantryPilot VERSION 1.0
    QML_FILES qml/Main.qml qml/InventoryPage.qml qml/PricesPage.qml
              qml/RecipesPage.qml qml/PlanPage.qml qml/Card.qml)
# seed ฝังไปกับโปรแกรม (Android อ่านไฟล์ข้างโปรแกรมไม่ได้) แล้ว backend คัดลอกไปโฟลเดอร์ข้อมูลแอปตอนเริ่ม
qt_add_resources(pantry_gui seed PREFIX "/seed" BASE "${CMAKE_SOURCE_DIR}/data"
    FILES ${CMAKE_SOURCE_DIR}/data/recipes.json ${CMAKE_SOURCE_DIR}/data/prices.json)
target_link_libraries(pantry_gui PRIVATE pantry_gui_backend Qt6::Quick Qt6::QuickControls2)
set_target_properties(pantry_gui PROPERTIES WIN32_EXECUTABLE ON MACOSX_BUNDLE ON
    QT_ANDROID_PACKAGE_NAME "io.github.dentenplay5555.pantrypilot"
    MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.dentenplay5555.pantrypilot"
    MACOSX_BUNDLE_BUNDLE_NAME "PantryPilot")
install(TARGETS pantry_gui RUNTIME DESTINATION bin BUNDLE DESTINATION . LIBRARY DESTINATION lib)

if(TARGET Qt6::Test AND NOT ANDROID AND NOT IOS)
    qt_add_executable(pantry_gui_tests tests/gui_test.cpp)
    target_link_libraries(pantry_gui_tests PRIVATE pantry_gui_backend Qt6::Test)
    target_compile_definitions(pantry_gui_tests PRIVATE PANTRY_TEST_DATA_DIR="${CMAKE_SOURCE_DIR}/data")
    add_test(NAME pantry_gui_tests COMMAND pantry_gui_tests)
    set_tests_properties(pantry_gui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
