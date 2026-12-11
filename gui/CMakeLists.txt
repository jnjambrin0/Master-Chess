add_library(localchessengine_gui_domain STATIC
    src/game_session.cpp
    src/game_session.hpp
    src/game_session_controller.cpp
    src/game_session_controller.hpp
    src/game_state.cpp
    src/game_state.hpp
    src/pgn.cpp
    src/pgn.hpp
)

localchessengine_apply_common_target_settings(localchessengine_gui_domain)
localchessengine_apply_sanitizer(localchessengine_gui_domain)

target_link_libraries(localchessengine_gui_domain PUBLIC
    localchessengine_core
)

target_include_directories(localchessengine_gui_domain PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

if(NOT LOCALCHESSENGINE_BUILD_GUI)
    return()
endif()

find_package(Qt6 REQUIRED COMPONENTS LinguistTools Widgets Svg)
qt_standard_project_setup(I18N_SOURCE_LANGUAGE en I18N_TRANSLATED_LANGUAGES es)

qt_add_resources(LOCALCHESSENGINE_GUI_RESOURCES
    resources/pieces.qrc
    resources/app.qrc
)
set(LOCALCHESSENGINE_APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/resources/macos/AppIcon.icns")
set_source_files_properties("${LOCALCHESSENGINE_APP_ICON}" PROPERTIES
    MACOSX_PACKAGE_LOCATION "Resources"
)

add_library(localchessengine_gui_ui STATIC
    src/app_icon.cpp
    src/app_icon.hpp
    src/app_settings.cpp
    src/app_settings.hpp
    src/board_accessibility.cpp
    src/board_accessibility.hpp
    src/board_geometry.cpp
    src/board_geometry.hpp
    src/board_widget.cpp
    src/board_widget.hpp
    src/board_viewport.cpp
    src/board_viewport.hpp
    src/engine_controller.cpp
    src/engine_controller.hpp
    src/engine_info_panel.cpp
    src/engine_info_panel.hpp
    src/evaluation_bar_widget.cpp
    src/evaluation_bar_widget.hpp
    src/evaluation_display.cpp
    src/evaluation_display.hpp
    src/game_sidebar.cpp
    src/game_sidebar.hpp
    src/main_window.cpp
    src/main_window_actions.cpp
    src/main_window_documents.cpp
    src/main_window.hpp
    src/move_list_model.cpp
    src/move_list_model.hpp
    src/new_game_dialog.cpp
    src/new_game_dialog.hpp
    src/preferences_dialog.cpp
    src/preferences_dialog.hpp
    src/translation_manager.cpp
    src/translation_manager.hpp
)

set_target_properties(localchessengine_gui_ui PROPERTIES AUTOMOC ON)

localchessengine_apply_common_target_settings(localchessengine_gui_ui)
localchessengine_apply_sanitizer(localchessengine_gui_ui)

target_link_libraries(localchessengine_gui_ui PUBLIC
    localchessengine_gui_domain
    Qt6::Widgets
    Qt6::Svg
)

target_include_directories(localchessengine_gui_ui PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

qt_add_translations(localchessengine_gui_ui
    SOURCE_TARGETS localchessengine_gui_ui
    TS_FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/i18n/localchessengine_es.ts"
             "${CMAKE_CURRENT_SOURCE_DIR}/resources/i18n/localchessengine_en.ts"
    RESOURCE_PREFIX "/i18n"
    NO_GENERATE_PLURALS_TS_FILE
)

qt_add_executable(localchessengine_gui
    MACOSX_BUNDLE
    ${LOCALCHESSENGINE_GUI_RESOURCES}
    ${LOCALCHESSENGINE_APP_ICON}
    src/main.cpp
)

localchessengine_apply_common_target_settings(localchessengine_gui)
localchessengine_apply_sanitizer(localchessengine_gui)

target_link_libraries(localchessengine_gui PRIVATE
    localchessengine_gui_ui
)

set_target_properties(localchessengine_gui PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "LocalChessEngine"
    MACOSX_BUNDLE_COPYRIGHT "Copyright (c) 2026 LocalChessEngine contributors"
    MACOSX_BUNDLE_GUI_IDENTIFIER "dev.localchessengine.gui"
    MACOSX_BUNDLE_INFO_STRING "LocalChessEngine Qt Widgets desktop shell"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_ICON_FILE "AppIcon.icns"
)

if(APPLE AND DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
    set(LOCALCHESSENGINE_QT_PLUGIN_ROOT
        "$<IF:$<CONFIG:Debug>,${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/debug/Qt6/plugins,${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/Qt6/plugins>"
    )
    set(LOCALCHESSENGINE_QT_DEBUG_SUFFIX "$<$<CONFIG:Debug>:_debug>")
    add_custom_command(TARGET localchessengine_gui POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/platforms"
        COMMAND "${CMAKE_COMMAND}" -E make_directory
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/styles"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${LOCALCHESSENGINE_QT_PLUGIN_ROOT}/platforms/libqcocoa${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.dylib"
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/platforms/"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${LOCALCHESSENGINE_QT_PLUGIN_ROOT}/styles/libqmacstyle${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.dylib"
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/styles/"
        COMMAND install_name_tool -rpath
                "@loader_path/../../../lib"
                "@loader_path/../../Frameworks"
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/platforms/libqcocoa${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.dylib"
        COMMAND install_name_tool -change
                "@rpath/libQt6Core${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.6.dylib"
                "@rpath/libQt6Core${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.${Qt6_VERSION}.dylib"
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/platforms/libqcocoa${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.dylib"
        COMMAND install_name_tool -change
                "@rpath/libQt6Gui${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.6.dylib"
                "@rpath/libQt6Gui${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.${Qt6_VERSION}.dylib"
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/platforms/libqcocoa${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.dylib"
        COMMAND install_name_tool -rpath
                "@loader_path/../../../lib"
                "@loader_path/../../Frameworks"
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/styles/libqmacstyle${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.dylib"
        COMMAND install_name_tool -change
                "@rpath/libQt6Core${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.6.dylib"
                "@rpath/libQt6Core${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.${Qt6_VERSION}.dylib"
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/styles/libqmacstyle${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.dylib"
        COMMAND install_name_tool -change
                "@rpath/libQt6Gui${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.6.dylib"
                "@rpath/libQt6Gui${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.${Qt6_VERSION}.dylib"
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/styles/libqmacstyle${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.dylib"
        COMMAND install_name_tool -change
                "@rpath/libQt6Widgets${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.6.dylib"
                "@rpath/libQt6Widgets${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.${Qt6_VERSION}.dylib"
                "$<TARGET_BUNDLE_CONTENT_DIR:localchessengine_gui>/PlugIns/styles/libqmacstyle${LOCALCHESSENGINE_QT_DEBUG_SUFFIX}.dylib"
        COMMENT "Copying Qt macOS platform plugins into LocalChessEngine.app"
        VERBATIM
    )
endif()
