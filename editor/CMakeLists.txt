find_package(OpenGL REQUIRED)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(sdl
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG 4efb4a0d95e8187a77f2574d197e6843e483c5bf) # release-3.4.22
FetchContent_Declare(imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG d0c9a5b26d92187759ede4d094e16161c3eaf65b) # v1.93.1-docking
FetchContent_Declare(imguizmo
  GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git
  GIT_TAG 5b473bc30438dc128520b90b688745bca85c4a91
  SOURCE_SUBDIR does-not-exist) # sources only; its CMake file is not used
FetchContent_MakeAvailable(sdl imgui imguizmo)

set(IMGUIZMO_SOURCE ${imguizmo_SOURCE_DIR}/ImGuizmo.cpp)
if(NOT EXISTS ${IMGUIZMO_SOURCE})
  set(IMGUIZMO_SOURCE ${imguizmo_SOURCE_DIR}/src/ImGuizmo.cpp)
endif()
get_filename_component(IMGUIZMO_INCLUDE ${IMGUIZMO_SOURCE} DIRECTORY)

add_library(p2e_imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
  ${IMGUIZMO_SOURCE})
target_include_directories(p2e_imgui SYSTEM PUBLIC
  ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/cpp ${IMGUIZMO_INCLUDE})
target_link_libraries(p2e_imgui PUBLIC SDL3::SDL3-static OpenGL::GL)
if(MSVC)
  target_compile_options(p2e_imgui PRIVATE /W0)
else()
  target_compile_options(p2e_imgui PRIVATE -w)
endif()

add_library(p2e_document STATIC app/document.cpp app/extensions.cpp)
target_include_directories(p2e_document PUBLIC app)
target_link_libraries(p2e_document PUBLIC p2e_cooker PRIVATE nlohmann_json::nlohmann_json)

# The commit, shown in About and the log so a report can name the build.
execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  OUTPUT_VARIABLE MERCURY_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT MERCURY_COMMIT)
  set(MERCURY_COMMIT unknown)
endif()

add_executable(mercury_editor
  app/main.cpp
  app/budget_panel.cpp
  app/build.cpp
  app/chrome.cpp
  app/compiler.cpp
  app/editor.cpp
  app/extensions_ui.cpp
  app/help.cpp
  app/game_data.cpp
  app/jobs.cpp
  app/inspector.cpp
  app/layout.cpp
  app/organizer.cpp
  app/play.cpp
  app/process.cpp
  app/scripts.cpp
  app/setup.cpp
  app/setup_ui.cpp
  app/stb_write.cpp
  app/theme.cpp
  viewport/renderer.cpp
  viewport/viewport.cpp)
set_target_properties(mercury_editor PROPERTIES OUTPUT_NAME mercury-engine WIN32_EXECUTABLE TRUE)
# The font and icon the program reads: beside it, or in the macOS bundle's Resources
# (which is what SDL_GetBasePath names there).
set(MERCURY_DATA_DIR $<TARGET_FILE_DIR:mercury_editor>)
if(WIN32)
  target_sources(mercury_editor PRIVATE ${PROJECT_SOURCE_DIR}/branding/mercury-engine.rc) # the program's icon
elseif(APPLE)
  set(MERCURY_DATA_DIR $<TARGET_BUNDLE_CONTENT_DIR:mercury_editor>/Resources)
  set(MERCURY_ICNS ${PROJECT_SOURCE_DIR}/branding/mercury-engine.icns)
  target_sources(mercury_editor PRIVATE ${MERCURY_ICNS})
  set_source_files_properties(${MERCURY_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(mercury_editor PROPERTIES MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_ICON_FILE mercury-engine.icns
    MACOSX_BUNDLE_BUNDLE_NAME "Mercury Engine"
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.johnson-cooper.mercury-engine
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
endif()
target_include_directories(mercury_editor PRIVATE viewport)
file(TO_CMAKE_PATH "${PROJECT_SOURCE_DIR}" P2E_SOURCE_PATH)
target_compile_definitions(mercury_editor PRIVATE P2E_SOURCE_DIR="${P2E_SOURCE_PATH}"
  MERCURY_VERSION="${PROJECT_VERSION}" MERCURY_COMMIT="${MERCURY_COMMIT}")
target_include_directories(mercury_editor SYSTEM PRIVATE ${stb_SOURCE_DIR})
target_link_libraries(mercury_editor PRIVATE nlohmann_json::nlohmann_json p2e_document p2e_imgui)
# The interface font (Apache-2.0) ships with Dear ImGui; it sits beside the program.
add_custom_command(TARGET mercury_editor POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf
          ${MERCURY_DATA_DIR}/fonts/Roboto-Medium.ttf
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${PROJECT_SOURCE_DIR}/branding/icon-256.png
          ${MERCURY_DATA_DIR}/mercury-engine.png
  VERBATIM)

# TinyCC, the compiler for project scripts and C extensions, beside the program.
if(NOT APPLE)
  include(tinycc.cmake)
  add_dependencies(mercury_editor mercury_tinycc)
  add_custom_command(TARGET mercury_editor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${MERCURY_TCC_BUILT} $<TARGET_FILE_DIR:mercury_editor>/tcc
    VERBATIM)
endif()

add_executable(p2e_document_tests ${PROJECT_SOURCE_DIR}/tests/unit/test_document.cpp)
target_link_libraries(p2e_document_tests PRIVATE p2e_document)
add_test(NAME document COMMAND p2e_document_tests)

add_executable(p2e_ui_tests ${PROJECT_SOURCE_DIR}/tests/unit/test_ui.cpp app/jobs.cpp app/layout.cpp app/process.cpp app/theme.cpp)
target_compile_definitions(p2e_ui_tests PRIVATE P2E_CMAKE_COMMAND="${CMAKE_COMMAND}")
target_link_libraries(p2e_ui_tests PRIVATE p2e_document p2e_imgui)
add_test(NAME ui COMMAND p2e_ui_tests)

# The compiler the editor uses, on the sample project's scripts and the C extensions.
add_executable(p2e_compiler_tests ${PROJECT_SOURCE_DIR}/tests/unit/test_compiler.cpp app/compiler.cpp app/process.cpp app/setup.cpp)
target_compile_definitions(p2e_compiler_tests PRIVATE P2E_SOURCE_DIR="${P2E_SOURCE_PATH}")
if(NOT APPLE)
  target_compile_definitions(p2e_compiler_tests PRIVATE MERCURY_TCC_DIR="${MERCURY_TCC_BUILT}")
  add_dependencies(p2e_compiler_tests mercury_tinycc)
endif()
target_link_libraries(p2e_compiler_tests PRIVATE p2e_document SDL3::SDL3-static)
add_test(NAME compiler COMMAND p2e_compiler_tests)

# Standalone network slice, using the editor's existing desktop renderer.
add_executable(netplay_desktop ${PROJECT_SOURCE_DIR}/tools/netplay/desktop.cpp viewport/renderer.cpp)
target_include_directories(netplay_desktop PRIVATE viewport)
target_link_libraries(netplay_desktop PRIVATE p2e_netgame p2e_udp_host SDL3::SDL3-static OpenGL::GL)
add_executable(netplay_arena_desktop ${PROJECT_SOURCE_DIR}/tools/netplay/arena_desktop.cpp viewport/renderer.cpp
  ${arena_script})
target_include_directories(netplay_arena_desktop PRIVATE viewport)
target_link_libraries(netplay_arena_desktop PRIVATE p2e_netgame p2e_udp_host SDL3::SDL3-static OpenGL::GL)
if(WIN32)
  target_link_libraries(netplay_arena_desktop PRIVATE winmm)
endif()
add_executable(netplay_racing_desktop ${PROJECT_SOURCE_DIR}/tools/netplay/racing_desktop.cpp viewport/renderer.cpp
  ${PROJECT_SOURCE_DIR}/samples/racing/scripts/racing.c)
target_include_directories(netplay_racing_desktop PRIVATE viewport)
target_link_libraries(netplay_racing_desktop PRIVATE p2e_netgame p2e_udp_host SDL3::SDL3-static OpenGL::GL)
if(WIN32)
  target_link_libraries(netplay_racing_desktop PRIVATE winmm)
endif()
add_executable(netplay_rpg_desktop ${PROJECT_SOURCE_DIR}/tools/netplay/rpg_desktop.cpp viewport/renderer.cpp
  ${PROJECT_SOURCE_DIR}/samples/rpg/scripts/rpg.c)
target_include_directories(netplay_rpg_desktop PRIVATE viewport)
target_link_libraries(netplay_rpg_desktop PRIVATE p2e_netgame p2e_udp_host SDL3::SDL3-static OpenGL::GL)
if(WIN32)
  target_link_libraries(netplay_rpg_desktop PRIVATE winmm)
endif()
if(WIN32)
  target_link_libraries(netplay_desktop PRIVATE winmm)
endif()

find_program(NETPLAY_NODE node)
find_program(NETPLAY_XVFB_RUN xvfb-run)
find_program(NETPLAY_XAUTH xauth)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NETPLAY_NODE AND NETPLAY_XVFB_RUN AND NETPLAY_XAUTH)
  add_test(NAME netplay_desktop COMMAND "${NETPLAY_XVFB_RUN}" -a "${NETPLAY_NODE}"
    "${PROJECT_SOURCE_DIR}/tools/netplay/desktop-demo.mjs" --check
    "$<TARGET_FILE:netplay_server>" "$<TARGET_FILE:netplay_desktop>" "$<TARGET_FILE:p2e_netgame_tests>"
    "${CMAKE_BINARY_DIR}/netplay-desktop")
  set_tests_properties(netplay_desktop PROPERTIES TIMEOUT 45 ENVIRONMENT "SDL_VIDEO_DRIVER=x11")
endif()

include(package.cmake)
