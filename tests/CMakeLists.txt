find_package(doctest CONFIG REQUIRED)

add_executable(localchessengine_tests
    bench_test.cpp
    bitboard_test.cpp
    eval_test.cpp
    gui_game_state_test.cpp
    gui_session_test.cpp
    make_unmake_test.cpp
    movegen_test.cpp
    movepick_test.cpp
    nnue_test.cpp
    nnue_data_test.cpp
    nnue_file_test.cpp
    perft_test.cpp
    pgn_test.cpp
    position_test.cpp
    rules_test.cpp
    search_test.cpp
    see_test.cpp
    smoke_test.cpp
    texel_test.cpp
    types_move_test.cpp
    tt_test.cpp
    uci_test.cpp
)

localchessengine_apply_common_target_settings(localchessengine_tests)
localchessengine_apply_sanitizer(localchessengine_tests)

target_link_libraries(localchessengine_tests PRIVATE
    localchessengine_gui_domain
    doctest::doctest
)

target_include_directories(localchessengine_tests PRIVATE
    "${CMAKE_SOURCE_DIR}/gui/src"
)

add_test(NAME localchessengine.smoke COMMAND localchessengine_tests)

if(LOCALCHESSENGINE_BUILD_GUI)
    find_package(Qt6 REQUIRED COMPONENTS Core Svg Test Widgets)

    add_executable(localchessengine_gui_tests
        engine_controller_test.cpp
    )

    localchessengine_apply_common_target_settings(localchessengine_gui_tests)
    localchessengine_apply_sanitizer(localchessengine_gui_tests)

    target_link_libraries(localchessengine_gui_tests PRIVATE
        localchessengine_gui_ui
        Qt6::Core
    )

    target_include_directories(localchessengine_gui_tests PRIVATE
        "${CMAKE_SOURCE_DIR}/gui/src"
    )

    add_test(NAME localchessengine.gui_engine_controller
             COMMAND localchessengine_gui_tests $<TARGET_FILE:localchessengine>)

    qt_add_resources(LOCALCHESSENGINE_GUI_TEST_RESOURCES
        ../gui/resources/pieces.qrc
        ../gui/resources/app.qrc
    )

    qt_add_executable(localchessengine_gui_widget_tests
        gui_widget_test.cpp
        ${LOCALCHESSENGINE_GUI_TEST_RESOURCES}
    )

    set_target_properties(localchessengine_gui_widget_tests PROPERTIES AUTOMOC ON)

    localchessengine_apply_common_target_settings(localchessengine_gui_widget_tests)
    localchessengine_apply_sanitizer(localchessengine_gui_widget_tests)

    target_link_libraries(localchessengine_gui_widget_tests PRIVATE
        localchessengine_gui_ui
        Qt6::Test
        Qt6::Widgets
    )

    add_test(NAME localchessengine.gui_widgets COMMAND localchessengine_gui_widget_tests)
endif()
