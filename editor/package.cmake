# A portable editor folder: `cpack -C Release` in the build directory writes an archive
# holding the editor, the cooker, the PS2 runtime sources and the licenses. Nothing in
# it refers to the source tree. PS2Build and PCSX2 are installed by the user (on Linux the
# C library headers too, and on macOS Apple's compiler); see docs/GETTING_STARTED.md.
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_COMPONENT p2e)
include(InstallRequiredSystemLibraries)

if(POLICY CMP0177)
  cmake_policy(SET CMP0177 NEW) # "./fonts" means "fonts"
endif()
if(APPLE)
  set(data mercury-engine.app/Contents/Resources) # the bundle is self-contained
else()
  set(data .)
endif()
install(TARGETS mercury_editor p2cook RUNTIME DESTINATION . COMPONENT p2e BUNDLE DESTINATION . COMPONENT p2e)
install(FILES ${PROJECT_SOURCE_DIR}/branding/icon-256.png DESTINATION ${data} RENAME mercury-engine.png COMPONENT p2e)
install(FILES ${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf DESTINATION ${data}/fonts COMPONENT p2e)
if(NOT APPLE)
  install(DIRECTORY ${MERCURY_TCC_BUILT}/ DESTINATION tcc USE_SOURCE_PERMISSIONS COMPONENT p2e)
  install(FILES ${tinycc_SOURCE_DIR}/COPYING DESTINATION licenses RENAME TinyCC-LGPL-2.1.txt COMPONENT p2e)
endif()
if(UNIX AND NOT APPLE)
  install(PROGRAMS ${PROJECT_SOURCE_DIR}/editor/linux/install-desktop-entry.sh DESTINATION . COMPONENT p2e)
endif()
install(DIRECTORY ${PROJECT_SOURCE_DIR}/runtime/common ${PROJECT_SOURCE_DIR}/runtime/ps2 ${PROJECT_SOURCE_DIR}/runtime/scripts
  DESTINATION ${data}/runtime COMPONENT p2e
  PATTERN build EXCLUDE
  PATTERN .ps2build EXCLUDE)
# The network client a build takes with the network feature; not the desktop socket.
install(DIRECTORY ${PROJECT_SOURCE_DIR}/runtime/net/include ${PROJECT_SOURCE_DIR}/runtime/net/src
  DESTINATION ${data}/runtime/net COMPONENT p2e)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/samples/ DESTINATION samples COMPONENT p2e)
install(FILES ${PROJECT_SOURCE_DIR}/LICENSE ${PROJECT_SOURCE_DIR}/README.md ${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md DESTINATION . COMPONENT p2e)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/docs/ DESTINATION docs COMPONENT p2e
  PATTERN research EXCLUDE
  PATTERN AGENT_COORDINATION.md EXCLUDE
  PATTERN MERCURY_ROADMAP.md EXCLUDE
  PATTERN orchestration EXCLUDE
  PATTERN EMULATOR_INSTANCES.md EXCLUDE
  PATTERN REFERENCE_RESEARCH.md EXCLUDE)

foreach(entry
    "SDL=${sdl_SOURCE_DIR}/LICENSE.txt"
    "Dear-ImGui=${imgui_SOURCE_DIR}/LICENSE.txt"
    "ImGuizmo=${imguizmo_SOURCE_DIR}/LICENSE"
    "nlohmann-json=${json_SOURCE_DIR}/LICENSE.MIT"
    "stb=${stb_SOURCE_DIR}/LICENSE"
    "cgltf=${cgltf_SOURCE_DIR}/LICENSE"
    "Roboto-Apache-2.0=${PROJECT_SOURCE_DIR}/licenses/Apache-2.0.txt")
  string(REGEX MATCH "^([^=]+)=(.*)$" matched "${entry}")
  install(FILES ${CMAKE_MATCH_2} DESTINATION licenses RENAME ${CMAKE_MATCH_1}.txt COMPONENT p2e)
endforeach()

if(WIN32)
  set(CPACK_GENERATOR ZIP)
else()
  set(CPACK_GENERATOR TGZ)
endif()
set(CPACK_PACKAGE_NAME mercury-engine)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_INSTALL_CMAKE_PROJECTS "${PROJECT_BINARY_DIR};p2e;p2e;/")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
include(CPack)
