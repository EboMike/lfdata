cmake_minimum_required(VERSION 3.24)
project(live_renderer C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# yaml-cpp (master / latest release compatible with CMake 3.5+)
set(YAML_MSVC_SHARED_RT ON CACHE BOOL "" FORCE)
FetchContent_Declare(
    yaml-cpp
    GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
    GIT_TAG master
)
set(YAML_CPP_BUILD_TESTS OFF CACHE INTERNAL "")
set(YAML_CPP_BUILD_TOOLS OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(yaml-cpp)

# GoogleTest
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.14.0
)
FetchContent_MakeAvailable(googletest)

# SDL2
if(WIN32 AND MSVC)
    FetchContent_Declare(
        sdl2_prebuilt
        URL https://github.com/libsdl-org/SDL/releases/download/release-2.30.11/SDL2-devel-2.30.11-VC.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(sdl2_prebuilt)
    set(SDL2_INCLUDE_DIR "${sdl2_prebuilt_SOURCE_DIR}/include")
    set(SDL2_LIB_DIR "${sdl2_prebuilt_SOURCE_DIR}/lib/x64")
    set(SDL2_DLL_PATH "${SDL2_LIB_DIR}/SDL2.dll")

    add_library(SDL2_lib SHARED IMPORTED GLOBAL)
    set_target_properties(SDL2_lib PROPERTIES
        IMPORTED_LOCATION "${SDL2_DLL_PATH}"
        IMPORTED_IMPLIB "${SDL2_LIB_DIR}/SDL2.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${SDL2_INCLUDE_DIR}"
    )
else()
    FetchContent_Declare(
        SDL2
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-2.30.11
    )
    FetchContent_MakeAvailable(SDL2)
    add_library(SDL2_lib ALIAS SDL2::SDL2)
endif()

# Dear ImGui
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.8
)
FetchContent_MakeAvailable(imgui)

# stb
FetchContent_Declare(
    stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG master
)
FetchContent_MakeAvailable(stb)

if(WIN32)
    set(SPOUT_BUILD_CMT OFF CACHE BOOL "" FORCE)
    set(SPOUT_BUILD_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SPOUT_BUILD_SPOUTDX OFF CACHE BOOL "" FORCE)
    set(SKIP_INSTALL_ALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        Spout2
        GIT_REPOSITORY https://github.com/leadedge/Spout2.git
        GIT_TAG 2.007.018
    )
    FetchContent_MakeAvailable(Spout2)
endif()

find_package(OpenGL REQUIRED)

add_library(imgui_sdl_gl3 STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui_sdl_gl3 PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui_sdl_gl3 PUBLIC
    SDL2_lib
    OpenGL::GL
)

# Core library
set(CORE_SOURCES
    color/lut_3d.cpp
    config/config_serializer.cpp
    config/env_loader.cpp
    config/local_preferences.cpp
    config/map_definition.cpp
    config/preferences_manager.cpp
    state/automation_engine.cpp
    state/live_state_store.cpp
    state/mock_game_state.cpp
    state/replay_store.cpp
    network/protocol_parser.cpp
    network/stream_event_delayer.cpp
    network/tcp_consumer_client.cpp
    render/rich_text_layout.cpp
    render/font_renderer.cpp
    components/game_timer_element.cpp
    components/game_momentum_component.cpp
    components/counter_component.cpp
    components/scorecard_helper.cpp
    components/text_component.cpp
    windows/element_property_inspector.cpp
    windows/feed_manager_window.cpp
    windows/latency_meter_window.cpp
    windows/main_control_window.cpp
    feeds/delayed_feed_buffer.cpp
    feeds/feed_stream_manager.cpp
    feeds/rtsp_feed_reader.cpp
    audio/audio_mixer.cpp
    audio/audio_output.cpp
    audio/sdl_audio_output.cpp
    windows/ui_editor_window.cpp
    windows/ui_editor_window_elements.cpp
    windows/ui_editor_interaction.cpp
    windows/visualization_window.cpp
    windows/window_manager.cpp
    diagnostics/crash_handler.cpp
    widgets/slider_float_with_input.cpp
    widgets/font_dialog.cpp
    widgets/file_dialog.cpp
    render/texture_fit.cpp
    render/render_geometry.cpp
    render/spout_output.cpp
    render/texture_downloader.cpp
    render/texture_manager.cpp
    render/movie_manager.cpp
    render/mf_video_reader.cpp
    components/list_animation_tracker.cpp
    components/messages_display_tracker.cpp
    components/event_scroller_tracker.cpp
    components/shake_tracker.cpp
    model/competition_team.cpp
    model/scheduled_game.cpp
    model/competition.cpp
    lfstats/competition_info.cpp
    lfstats/lfstats_fetcher.cpp
    iplaylaserforce/center_short_names.cpp
    iplaylaserforce/iplaylaserforce_fetcher.cpp
)

add_library(live_renderer_core STATIC ${CORE_SOURCES})
target_include_directories(live_renderer_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${stb_SOURCE_DIR}
)
target_link_libraries(live_renderer_core PUBLIC
    yaml-cpp::yaml-cpp
    imgui_sdl_gl3
)

if(WIN32)
    target_link_libraries(live_renderer_core PUBLIC
        ws2_32 comdlg32 dbghelp gdi32 advapi32
        mfplat mfreadwrite mfuuid propsys winhttp
        Spout_static)
endif()

# Tests
enable_testing()

add_executable(live_renderer_tests
    tests/test_protocol_parser.cpp
    tests/test_config_serializer.cpp
    tests/test_env_loader.cpp
    tests/test_rich_text_layout.cpp
    tests/test_counter_component.cpp
    tests/test_text_component.cpp
    tests/test_scorecard_sorting.cpp
    tests/test_main_control_window.cpp
    tests/test_feed_manager.cpp
    tests/test_latency_meter.cpp
    tests/test_ui_editor_window.cpp
    tests/test_visualization_window.cpp
    tests/test_window_manager.cpp
    tests/test_preferences_manager.cpp
    tests/test_ui_editor_interaction.cpp
    tests/test_crash_handler.cpp
    tests/test_slider_float_with_input.cpp
    tests/test_font_dialog.cpp
    tests/test_file_dialog.cpp
    tests/test_font_renderer.cpp
    tests/test_texture_fit.cpp
    tests/test_texture_downloader.cpp
    tests/test_texture_manager.cpp
    tests/test_movie_manager.cpp
    tests/test_mf_video_reader.cpp
    tests/test_list_animation_tracker.cpp
    tests/test_messages_display_tracker.cpp
    tests/test_event_scroller_tracker.cpp
    tests/test_render_geometry.cpp
    tests/test_spout_output.cpp
    tests/test_competition.cpp
    tests/test_lfstats_fetcher.cpp
    tests/test_iplaylaserforce_fetcher.cpp
    tests/test_shake_tracker.cpp
    tests/test_element_property_inspector.cpp
    tests/test_game_momentum_component.cpp
    tests/test_stream_event_delayer.cpp
    tests/test_map_definition.cpp
    tests/test_audio_mixer.cpp
    tests/test_automation_engine.cpp
    tests/test_lut_3d.cpp
    tests/test_replay_store.cpp
)
target_link_libraries(live_renderer_tests PRIVATE
    live_renderer_core
    gtest_main
)

include(GoogleTest)
gtest_discover_tests(live_renderer_tests)

# Main executable
add_executable(live_renderer
    main.cpp
)
target_link_libraries(live_renderer PRIVATE
    live_renderer_core
)

if(WIN32 AND MSVC)
    add_custom_command(TARGET live_renderer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${SDL2_DLL_PATH}"
            "$<TARGET_FILE_DIR:live_renderer>"
    )
    add_custom_command(TARGET live_renderer_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${SDL2_DLL_PATH}"
            "$<TARGET_FILE_DIR:live_renderer_tests>"
    )
endif()
