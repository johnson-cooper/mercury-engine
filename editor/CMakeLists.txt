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

add_library(p2e_document STATIC app/document.cpp)
target_include_directories(p2e_document PUBLIC app)
target_link_libraries(p2e_document PUBLIC p2e_cooker)

add_executable(p2e_editor
  app/main.cpp
  app/budget_panel.cpp
  app/build.cpp
  app/chrome.cpp
  app/editor.cpp
  app/inspector.cpp
  app/layout.cpp
  app/play.cpp
  app/scripts.cpp
  app/stb_write.cpp
  app/theme.cpp
  viewport/renderer.cpp
  viewport/viewport.cpp)
target_include_directories(p2e_editor PRIVATE viewport)
file(TO_CMAKE_PATH "${PROJECT_SOURCE_DIR}" P2E_SOURCE_PATH)
# Project scripts are compiled for Play mode with the CMake that built the editor (P2E_CMAKE overrides).
target_compile_definitions(p2e_editor PRIVATE P2E_SOURCE_DIR="${P2E_SOURCE_PATH}" P2E_CMAKE_COMMAND="${CMAKE_COMMAND}")
target_include_directories(p2e_editor SYSTEM PRIVATE ${stb_SOURCE_DIR})
target_link_libraries(p2e_editor PRIVATE p2e_document p2e_imgui)
# The interface font (Apache-2.0) ships with Dear ImGui; it sits beside the program.
add_custom_command(TARGET p2e_editor POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different ${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf
          $<TARGET_FILE_DIR:p2e_editor>/fonts/Roboto-Medium.ttf
  VERBATIM)

add_executable(p2e_document_tests ${PROJECT_SOURCE_DIR}/tests/unit/test_document.cpp)
target_link_libraries(p2e_document_tests PRIVATE p2e_document)
add_test(NAME document COMMAND p2e_document_tests)

add_executable(p2e_ui_tests ${PROJECT_SOURCE_DIR}/tests/unit/test_ui.cpp app/layout.cpp app/theme.cpp)
target_link_libraries(p2e_ui_tests PRIVATE p2e_document p2e_imgui)
add_test(NAME ui COMMAND p2e_ui_tests)

include(package.cmake)
