# Desktop editor and host tools. The PS2 runtime is built by PS2Build, never by this.
cmake_minimum_required(VERSION 3.24)
# Without this a macOS build runs only on the version that built it, or newer.
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.3" CACHE STRING "Oldest macOS the programs run on")
project(mercury_engine VERSION 0.6.6 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(P2E_BUILD_EDITOR "Build the desktop editor" ON)
option(P2E_ASAN "Build with AddressSanitizer" OFF)

if(MSVC)
  add_compile_options(/W4 /utf-8 /permissive-)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
  if(P2E_ASAN)
    add_compile_options(/fsanitize=address)
  endif()
else()
  add_compile_options(-Wall -Wextra)
  if(P2E_ASAN)
    add_compile_options(-fsanitize=address,undefined)
    add_link_options(-fsanitize=address,undefined)
  endif()
endif()

include(FetchContent)
# Pinned versions; record changes in THIRD_PARTY_NOTICES.md.
FetchContent_Declare(json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)
FetchContent_Declare(stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG 21866938dc8288aec83f31bb02e655a0d3847cd7)
FetchContent_Declare(cgltf
  GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
  GIT_TAG 360db1a95480fe102ae9c69b27c5d101167ff5ba) # v1.15, MIT
FetchContent_MakeAvailable(json stb cgltf)

add_library(p2e_runtime STATIC
  runtime/common/src/chase.c
  runtime/common/src/collision.c
  runtime/common/src/driver.c
  runtime/common/src/fps.c
  runtime/common/src/gameplay.c
  runtime/common/src/math.c
  runtime/common/src/mixer.c
  runtime/common/src/pak.c
  runtime/common/src/player2d.c
  runtime/common/src/race.c
  runtime/common/src/render.c
  runtime/common/src/save.c
  runtime/common/src/sector.c runtime/common/src/particles.c
  runtime/common/src/skin.c
  runtime/common/src/ui.c
  runtime/common/src/vehicle.c
  runtime/common/src/world.c)
target_include_directories(p2e_runtime PUBLIC runtime/common/include)
if(NOT MSVC)
  target_link_libraries(p2e_runtime PUBLIC m)
endif()

# The gameplay sample's script is a real source file, embedded so the template can write it out.
set(sample_script ${CMAKE_CURRENT_SOURCE_DIR}/samples/gameplay/scripts/lantern.c)
file(READ ${sample_script} sample_hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," sample_bytes "${sample_hex}")
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/sample_scripts.h
  CONTENT "static const unsigned char kLanternScript[] = {@sample_bytes@};\n" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${sample_script})

set(arena_script ${CMAKE_CURRENT_SOURCE_DIR}/samples/arena/scripts/arena.c)
file(READ ${arena_script} arena_hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," arena_bytes "${arena_hex}")
file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/arena_script.h
  CONTENT "static const unsigned char kArenaScript[] = {@arena_bytes@};\n" @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${arena_script})

# The rpg template's script and game data, embedded the same way.
function(p2e_embed source header symbol)
  file(READ ${source} hex HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
  file(CONFIGURE OUTPUT ${CMAKE_BINARY_DIR}/generated/${header}
    CONTENT "static const unsigned char ${symbol}[] = {@bytes@};\n" @ONLY)
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${source})
endfunction()
p2e_embed(${CMAKE_CURRENT_SOURCE_DIR}/samples/rpg/scripts/rpg.c rpg_script.h kRpgScript)
p2e_embed(${CMAKE_CURRENT_SOURCE_DIR}/samples/rpg/data/game.p2data rpg_data.h kRpgData)
p2e_embed(${CMAKE_CURRENT_SOURCE_DIR}/samples/racing/scripts/racing.c racing_script.h kRacingScript)

add_library(p2e_cooker STATIC
  tools/asset_cooker/arena.cpp
  tools/asset_cooker/atlas.cpp
  tools/asset_cooker/audio.cpp
  tools/asset_cooker/benchmark.cpp
  tools/asset_cooker/budget.cpp
  tools/asset_cooker/telemetry.cpp
  tools/asset_cooker/cgltf_impl.cpp
  tools/asset_cooker/cook.cpp
  tools/asset_cooker/firstperson.cpp
  tools/asset_cooker/gameplay.cpp
  tools/asset_cooker/mesh.cpp
  tools/asset_cooker/package.cpp
  tools/asset_cooker/server_export.cpp
  tools/asset_cooker/palette.cpp
  tools/asset_cooker/platformer.cpp
  tools/asset_cooker/prefab.cpp
  tools/asset_cooker/project.cpp
  tools/asset_cooker/racing.cpp
  tools/asset_cooker/rpg.cpp
  tools/asset_cooker/skin_import.cpp
  tools/asset_cooker/staging.cpp
  tools/asset_cooker/stb_impl.cpp)
target_include_directories(p2e_cooker PUBLIC tools/asset_cooker)
target_include_directories(p2e_cooker PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_include_directories(p2e_cooker SYSTEM PRIVATE ${stb_SOURCE_DIR} ${cgltf_SOURCE_DIR})
target_link_libraries(p2e_cooker PUBLIC p2e_runtime PRIVATE nlohmann_json::nlohmann_json)

add_executable(p2cook tools/asset_cooker/main.cpp)
target_link_libraries(p2cook PRIVATE p2e_cooker)

enable_testing()
add_executable(p2e_tests
  tests/unit/core/main.cpp
  tests/unit/core/harness.cpp
  tests/unit/core/test_actors.cpp
  tests/unit/core/test_assets.cpp
  tests/unit/core/test_atlas.cpp
  tests/unit/core/test_audio.cpp
  tests/unit/core/test_budgets.cpp
  tests/unit/core/test_collision.cpp
  tests/unit/core/test_document.cpp
  tests/unit/core/test_firstperson.cpp
  tests/unit/core/test_gameplay.cpp
  tests/unit/core/test_golden.cpp
  tests/unit/core/test_platformer.cpp
  tests/unit/core/test_replay.cpp
  tests/unit/core/test_roundtrip.cpp
  tests/unit/core/test_sample.cpp
  tests/unit/core/test_scale.cpp
  tests/unit/core/test_skin.cpp
  tests/unit/core/test_sectors.cpp tests/unit/core/test_particles.cpp tests/unit/core/test_sky.cpp tests/unit/core/test_decals.cpp tests/unit/core/test_ui.cpp tests/unit/core/test_vehicles.cpp
  tests/unit/core/test_text.cpp
  samples/gameplay/scripts/lantern.c)
target_link_libraries(p2e_tests PRIVATE p2e_cooker nlohmann_json::nlohmann_json)
target_include_directories(p2e_tests SYSTEM PRIVATE ${cgltf_SOURCE_DIR})
file(TO_CMAKE_PATH "${PROJECT_SOURCE_DIR}/tests/fixtures" P2E_FIXTURE_PATH)
target_compile_definitions(p2e_tests PRIVATE P2E_FIXTURE_DIR="${P2E_FIXTURE_PATH}")
# One test per area of tests/unit/core/main.cpp.
foreach(area document audio platformer firstperson gltf textures gameplay sample prefabs budgets telemetry scale
    streaming golden replay roundtrip collision actors text skinning animation atlas sectors particles sky decals ui vehicles)
  add_test(NAME core.${area} COMMAND p2e_tests ${area})
endforeach()

set_tests_properties(core.text PROPERTIES TIMEOUT 30)

add_executable(p2e_level_inspection_tests tests/unit/test_level_inspection.cpp editor/app/level_inspection.cpp)
target_include_directories(p2e_level_inspection_tests PRIVATE editor/app)
target_link_libraries(p2e_level_inspection_tests PRIVATE p2e_cooker)
add_test(NAME level_inspection COMMAND p2e_level_inspection_tests "${CMAKE_CURRENT_BINARY_DIR}/level-inspection-fixture")

add_executable(p2e_arena_tests tests/unit/arena/match.cpp samples/arena/scripts/arena.c)
target_link_libraries(p2e_arena_tests PRIVATE p2e_cooker)
add_test(NAME core.arena COMMAND p2e_arena_tests "${CMAKE_CURRENT_BINARY_DIR}/arena-host" "${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/arena/expected.txt")


add_executable(p2e_rpg_tests tests/unit/rpg/play.cpp samples/rpg/scripts/rpg.c)
target_link_libraries(p2e_rpg_tests PRIVATE p2e_cooker)
add_test(NAME core.rpg COMMAND p2e_rpg_tests "${CMAKE_CURRENT_BINARY_DIR}/rpg-host" "${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/rpg/expected.txt")

add_executable(p2e_skills_hud_tests tests/unit/skills_hud/play.cpp samples/skills_hud/scripts/skills_hud.c)
target_link_libraries(p2e_skills_hud_tests PRIVATE p2e_cooker)
add_test(NAME core.skills_hud COMMAND p2e_skills_hud_tests "${CMAKE_CURRENT_SOURCE_DIR}/samples/skills_hud/project.p2proj")

add_executable(p2e_racing_tests tests/unit/racing/play.cpp samples/racing/scripts/racing.c)
target_link_libraries(p2e_racing_tests PRIVATE p2e_cooker)
add_test(NAME core.racing COMMAND p2e_racing_tests "${CMAKE_CURRENT_BINARY_DIR}/racing-host" "${CMAKE_CURRENT_SOURCE_DIR}/tests/unit/racing/expected.txt")

# The golden PAK played by the runtime alone: no cooker, no editor.
# Host half of the PCSX2 skinning check (tests/emulator/skinning.mjs).
add_executable(p2e_skin_dump tests/unit/skin_dump.c)
target_link_libraries(p2e_skin_dump PRIVATE p2e_runtime)

# Host half of the PCSX2 vehicle check (tests/emulator/vehicles.mjs).
add_executable(p2e_race_dump tests/unit/race_dump.c)
target_link_libraries(p2e_race_dump PRIVATE p2e_runtime)

# Host half of the PCSX2 animation check (tests/emulator/anim.mjs): it runs the
# same behaviours as the console.
add_executable(p2e_anim_dump tests/unit/anim_dump.c tests/emulator/anim.c)
target_link_libraries(p2e_anim_dump PRIVATE p2e_runtime)

add_executable(p2e_headless_tests tests/unit/test_headless.cpp tests/fixtures/golden/project/scripts/golden.c)
target_link_libraries(p2e_headless_tests PRIVATE p2e_runtime)
target_compile_definitions(p2e_headless_tests PRIVATE P2E_FIXTURE_DIR="${P2E_FIXTURE_PATH}")
add_test(NAME headless COMMAND p2e_headless_tests)

# Only these host tests compile the optional network protocol.
set(net_test_sources
  runtime/net/src/codec.c
  runtime/net/src/window.c
  runtime/net/src/loopback.c)
add_executable(p2e_net_tests ${net_test_sources} tests/unit/net/test_net.c)
target_include_directories(p2e_net_tests PRIVATE runtime/net/include)
add_test(NAME net COMMAND p2e_net_tests)

add_executable(p2e_session_tests ${net_test_sources} runtime/net/src/session.c tests/unit/net/test_session.c)
target_include_directories(p2e_session_tests PRIVATE runtime/net/include)
add_test(NAME session COMMAND p2e_session_tests)

add_library(p2e_udp_host STATIC runtime/net/host/udp.c)
target_include_directories(p2e_udp_host PUBLIC runtime/net/include)
if(WIN32)
  target_link_libraries(p2e_udp_host PRIVATE ws2_32)
endif()
find_package(Threads REQUIRED)
add_executable(p2e_udp_tests tests/unit/net/test_udp.cpp)
target_link_libraries(p2e_udp_tests PRIVATE p2e_udp_host Threads::Threads)
add_test(NAME udp COMMAND p2e_udp_tests)

# The two-player game over the protocol, and its programs. Desktop hosts only.
# netconfig and netplay are the console client's settings and states, tested here.
add_executable(p2e_netconfig_tests runtime/net/src/netconfig.c tests/unit/net/test_netconfig.c)
target_include_directories(p2e_netconfig_tests PRIVATE runtime/net/include)
add_test(NAME netconfig COMMAND p2e_netconfig_tests)

add_executable(p2e_netmatch_tests runtime/net/src/netmatch.c tests/unit/net/test_netmatch.c)
target_include_directories(p2e_netmatch_tests PRIVATE runtime/net/include)
add_test(NAME netmatch COMMAND p2e_netmatch_tests)

add_executable(p2e_srvconfig_tests runtime/net/src/srvconfig.c tests/unit/net/test_srvconfig.c)
target_include_directories(p2e_srvconfig_tests PRIVATE runtime/net/include)
add_test(NAME srvconfig COMMAND p2e_srvconfig_tests)

add_executable(p2e_serverlog_tests tests/unit/net/test_serverlog.c)
add_test(NAME serverlog COMMAND p2e_serverlog_tests WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})

add_library(p2e_netgame STATIC ${net_test_sources} runtime/net/src/session.c runtime/net/src/netgame.c
  runtime/net/src/netarena.c runtime/net/src/netmatch.c runtime/net/src/srvconfig.c runtime/net/src/netparty.c runtime/net/src/netplay.c runtime/net/src/predict.c
  runtime/net/src/interpolate.c runtime/net/src/lagcomp.c runtime/net/src/netrace.c)
target_include_directories(p2e_netgame PUBLIC runtime/net/include)
target_link_libraries(p2e_netgame PUBLIC p2e_runtime)
foreach(side server client)
  add_executable(netplay_${side} tools/netplay/${side}.c)
  target_link_libraries(netplay_${side} PRIVATE p2e_netgame p2e_udp_host)
  if(WIN32)
    target_link_libraries(netplay_${side} PRIVATE winmm)
  endif()
endforeach()
# The arena's dedicated server carries the arena template's script.
add_executable(netplay_arena_server tools/netplay/arena_server.c ${arena_script})
target_link_libraries(netplay_arena_server PRIVATE p2e_netgame p2e_udp_host)
if(WIN32)
  target_link_libraries(netplay_arena_server PRIVATE winmm)
endif()
# The racing server runs no scripts: its rules are in C (runtime/net/src/netrace.c). Its bot carries the
# racing template's view script, as a client does.
set(racing_script ${CMAKE_CURRENT_SOURCE_DIR}/samples/racing/scripts/racing.c)
add_executable(netplay_racing_server tools/netplay/racing_server.c)
add_executable(netplay_racing_bot tools/netplay/racing_bot.c ${racing_script})
foreach(program netplay_racing_server netplay_racing_bot)
  target_link_libraries(${program} PRIVATE p2e_netgame p2e_udp_host)
  if(WIN32)
    target_link_libraries(${program} PRIVATE winmm)
  endif()
endforeach()
set(rpg_script ${CMAKE_CURRENT_SOURCE_DIR}/samples/rpg/scripts/rpg.c)
add_executable(netplay_rpg_server tools/netplay/rpg_server.c ${rpg_script})
target_link_libraries(netplay_rpg_server PRIVATE p2e_netgame p2e_udp_host)
if(WIN32)
  target_link_libraries(netplay_rpg_server PRIVATE winmm)
endif()
add_dependencies(p2cook netplay_arena_server netplay_rpg_server netplay_racing_server)

# Scripted clients with no window, for the long and hostile runs
# (tools/netplay/soak.mjs, hostile.mjs).
add_executable(netplay_arena_bot tools/netplay/bot.c ${arena_script})
add_executable(netplay_rpg_bot tools/netplay/bot.c ${rpg_script})
target_compile_definitions(netplay_rpg_bot PRIVATE BOT_PARTY)
foreach(game arena rpg)
  target_link_libraries(netplay_${game}_bot PRIVATE p2e_netgame p2e_udp_host)
  if(WIN32)
    target_link_libraries(netplay_${game}_bot PRIVATE winmm)
  endif()
endforeach()
add_executable(p2e_netarena_tests tests/unit/net/test_netarena.cpp ${arena_script})
target_include_directories(p2e_netarena_tests PRIVATE tools/netplay)
target_link_libraries(p2e_netarena_tests PRIVATE p2e_netgame p2e_cooker)
add_test(NAME netarena COMMAND p2e_netarena_tests)
add_executable(p2e_netlobby_tests tests/unit/net/test_netlobby.cpp ${arena_script})
target_include_directories(p2e_netlobby_tests PRIVATE tools/netplay)
target_link_libraries(p2e_netlobby_tests PRIVATE p2e_netgame p2e_cooker)
add_test(NAME netlobby COMMAND p2e_netlobby_tests)
set_tests_properties(netlobby PROPERTIES TIMEOUT 300)
add_executable(p2e_netrace_tests tests/unit/net/test_netrace.cpp ${CMAKE_CURRENT_SOURCE_DIR}/samples/racing/scripts/racing.c)
target_include_directories(p2e_netrace_tests PRIVATE tools/netplay)
target_link_libraries(p2e_netrace_tests PRIVATE p2e_netgame p2e_cooker)
add_test(NAME netrace COMMAND p2e_netrace_tests)
set_tests_properties(netrace PROPERTIES TIMEOUT 600)
add_executable(p2e_netparty_tests tests/unit/net/test_netparty.cpp ${rpg_script})
target_include_directories(p2e_netparty_tests PRIVATE tools/netplay)
target_link_libraries(p2e_netparty_tests PRIVATE p2e_netgame p2e_cooker)
add_test(NAME netparty COMMAND p2e_netparty_tests)
set_tests_properties(netparty PROPERTIES TIMEOUT 180)
set_tests_properties(netarena PROPERTIES TIMEOUT 180)
add_executable(p2e_netplay_tests tests/unit/net/test_netplay.cpp runtime/net/src/netconfig.c ${arena_script})
target_include_directories(p2e_netplay_tests PRIVATE tools/netplay)
target_link_libraries(p2e_netplay_tests PRIVATE p2e_netgame p2e_cooker)
add_test(NAME netplay_client_states COMMAND p2e_netplay_tests)
set_tests_properties(netplay_client_states PROPERTIES TIMEOUT 180)
add_executable(p2e_netgame_tests tests/unit/net/test_netgame.cpp)
target_link_libraries(p2e_netgame_tests PRIVATE p2e_netgame p2e_cooker)
add_test(NAME netgame COMMAND p2e_netgame_tests)
add_test(NAME netplay COMMAND ${CMAKE_COMMAND}
  -DSERVER=$<TARGET_FILE:netplay_server> -DCLIENT=$<TARGET_FILE:netplay_client>
  -DFIXTURE=$<TARGET_FILE:p2e_netgame_tests> -DDIR=${CMAKE_BINARY_DIR}/netplay
  -P ${PROJECT_SOURCE_DIR}/tests/unit/net/netplay_test.cmake)
set_tests_properties(netplay PROPERTIES TIMEOUT 120)

add_test(NAME server_export COMMAND ${CMAKE_COMMAND}
  "-DCOOKER=$<TARGET_FILE:p2cook>" "-DTOOLS=$<TARGET_FILE_DIR:p2cook>"
  "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/server-export" "-DEXE=${CMAKE_EXECUTABLE_SUFFIX}"
  -P "${PROJECT_SOURCE_DIR}/tests/unit/net/server_export_test.cmake")
set_tests_properties(server_export PROPERTIES TIMEOUT 90)
add_test(NAME racing_server_export COMMAND ${CMAKE_COMMAND}
  "-DCOOKER=$<TARGET_FILE:p2cook>" "-DTOOLS=$<TARGET_FILE_DIR:p2cook>"
  "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/server-export" "-DEXE=${CMAKE_EXECUTABLE_SUFFIX}"
  -DGAMES=racing -P "${PROJECT_SOURCE_DIR}/tests/unit/net/server_export_test.cmake")
set_tests_properties(racing_server_export PROPERTIES TIMEOUT 180)

add_executable(p2e_network_profile_tests tests/unit/net/test_network_profile.cpp)
target_link_libraries(p2e_network_profile_tests PRIVATE p2e_cooker)
add_test(NAME network_profile COMMAND p2e_network_profile_tests)

# Reflect the named snapshot records and codec table sizes into the host inspector.
set(snapshot_headers
  "${PROJECT_SOURCE_DIR}/runtime/net/include/p2e/net.h"
  "${PROJECT_SOURCE_DIR}/runtime/net/include/p2e/netmatch.h")
set(snapshot_codec "${PROJECT_SOURCE_DIR}/runtime/net/src/codec.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${snapshot_headers} "${snapshot_codec}")
set(snapshot_declarations "")
foreach(header IN LISTS snapshot_headers)
  file(READ "${header}" content)
  string(APPEND snapshot_declarations "\n${content}")
endforeach()
string(REGEX REPLACE "/\\*([^*]|\\*+[^*/])*\\*+/" "" snapshot_declarations "${snapshot_declarations}")
set(replication_tables "#pragma once\nnamespace p2e::wire {\n")
foreach(layout IN ITEMS P2eNetWorldActor P2eNetWorldEntity P2eNetWorldSnapshot P2eNetPartyPlayer
    P2eNetPartyMoved P2eNetParty P2eNetRaceCar P2eNetRace P2eNetMatchInfo)
  string(REGEX MATCH "typedef struct ${layout} [{]([^}]*)[}]" declaration "${snapshot_declarations}")
  if(NOT declaration)
    message(FATAL_ERROR "Snapshot inspector cannot find ${layout}")
  endif()
  set(members "")
  set(body "${CMAKE_MATCH_1}")
  foreach(field IN LISTS body)
    string(STRIP "${field}" field)
    if(NOT field STREQUAL "")
      string(REGEX REPLACE "^[a-zA-Z_0-9]+[ \t]+" "" fields "${field}")
      string(REGEX REPLACE "\\[[^]]*\\]" "" fields "${fields}")
      list(APPEND members "${fields}")
    endif()
  endforeach()
  list(JOIN members ", " fields)
  string(APPEND replication_tables "inline constexpr char ${layout}[] = \"${fields}\";\n")
endforeach()
file(READ "${snapshot_codec}" snapshot_codec_text)
foreach(size IN ITEMS WORLD_PREFIX ACTOR_BYTES ENTITY_BYTES PARTY_PREFIX PARTY_PLAYER_BYTES PARTY_MOVED_BYTES
    RACE_PREFIX RACE_CAR_BYTES)
  string(REGEX MATCH "[ ,\n]${size}[ \t]*=[ \t]*([0-9]+)" definition "${snapshot_codec_text}")
  if(NOT definition)
    message(FATAL_ERROR "Snapshot inspector cannot find ${size} in the codec table")
  endif()
  string(APPEND replication_tables "inline constexpr unsigned ${size} = ${CMAKE_MATCH_1};\n")
endforeach()
string(APPEND replication_tables "}\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/replication_tables.hpp" CONTENT "${replication_tables}")

add_library(p2e_replication_inspection STATIC editor/app/replication_inspection.cpp)
target_include_directories(p2e_replication_inspection PUBLIC editor/app runtime/net/include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(p2e_replication_inspection PUBLIC p2e_cooker)
add_executable(p2e_replication_inspection_tests tests/unit/net/test_replication_inspection.cpp)
target_link_libraries(p2e_replication_inspection_tests PRIVATE p2e_replication_inspection p2e_netgame)
add_test(NAME replication_inspection COMMAND p2e_replication_inspection_tests)

if(P2E_BUILD_EDITOR)
  add_subdirectory(editor)
  target_sources(mercury_editor PRIVATE editor/app/net_playtest.cpp editor/app/net_playtest_ui.cpp editor/app/model_inspector.cpp
    editor/app/level_inspection.cpp editor/app/level_tools.cpp editor/app/replication_ui.cpp)
  target_link_libraries(mercury_editor PRIVATE p2e_replication_inspection)
  set(network_copies netplay_arena_server netplay_rpg_server netplay_racing_server)
  set(network_tools ${network_copies} netplay_arena_desktop netplay_rpg_desktop netplay_racing_desktop)
  set(network_directory $<TARGET_FILE_DIR:mercury_editor>)
  if(APPLE)
    set(network_directory $<TARGET_BUNDLE_CONTENT_DIR:mercury_editor>/Resources)
    set(network_copies ${network_tools})
    install(TARGETS ${network_tools} RUNTIME DESTINATION mercury-engine.app/Contents/Resources COMPONENT p2e)
  endif()
  install(TARGETS ${network_tools} RUNTIME DESTINATION . COMPONENT p2e)
  add_custom_target(mercury_net_tools)
  add_dependencies(mercury_net_tools ${network_tools})
  foreach(tool IN LISTS network_copies)
    add_custom_command(TARGET mercury_net_tools POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "${network_directory}"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:${tool}>" "${network_directory}"
      VERBATIM)
  endforeach()
  add_dependencies(mercury_editor mercury_net_tools)
endif()

if(WIN32 OR P2E_BUILD_EDITOR)
  add_executable(p2e_playtest_process_tests tests/unit/net/test_playtest_process.cpp
    editor/app/net_playtest.cpp editor/app/process.cpp)
  target_include_directories(p2e_playtest_process_tests PRIVATE ${PROJECT_SOURCE_DIR})
  target_link_libraries(p2e_playtest_process_tests PRIVATE Threads::Threads)
  if(NOT WIN32)
    target_link_libraries(p2e_playtest_process_tests PRIVATE SDL3::SDL3-static)
  endif()
  add_test(NAME playtest_process COMMAND p2e_playtest_process_tests --test "${CMAKE_CURRENT_BINARY_DIR}/playtest-process")
  set_tests_properties(playtest_process PROPERTIES TIMEOUT 20)
endif()

# Offline programs link no network code: configuring fails if one comes to.
foreach(offline p2e_runtime p2e_cooker p2cook p2e_document mercury_editor)
  set(pending ${offline})
  set(seen)
  while(pending AND TARGET ${offline})
    list(POP_FRONT pending target)
    if(target IN_LIST seen)
      continue()
    endif()
    list(APPEND seen ${target})
    if(target MATCHES "^p2e_(netgame|udp)")
      message(FATAL_ERROR "${offline} links network code through ${target}")
    endif()
    if(TARGET ${target})
      get_target_property(type ${target} TYPE)
      if(NOT type STREQUAL "INTERFACE_LIBRARY")
        get_target_property(links ${target} LINK_LIBRARIES)
        get_target_property(sources ${target} SOURCES)
        if(sources MATCHES "runtime/net/")
          message(FATAL_ERROR "${target}, part of ${offline}, compiles network code")
        endif()
        if(links)
          list(APPEND pending ${links})
        endif()
      endif()
    endif()
  endwhile()
endforeach()

# Windows programs take file names and arguments as UTF-8, whatever the system's code page.
if(WIN32)
  foreach(program p2cook p2e_tests p2e_rpg_tests p2e_racing_tests p2e_headless_tests p2e_net_tests p2e_session_tests
      netplay_server netplay_client netplay_desktop netplay_arena_server netplay_arena_desktop
      netplay_rpg_server netplay_rpg_desktop netplay_arena_bot netplay_rpg_bot netplay_racing_server netplay_racing_bot netplay_racing_desktop p2e_netparty_tests p2e_netlobby_tests p2e_netrace_tests p2e_serverlog_tests
      p2e_netgame_tests p2e_netarena_tests p2e_netplay_tests p2e_netconfig_tests mercury_editor p2e_document_tests p2e_ui_tests p2e_compiler_tests)
    if(TARGET ${program})
      target_sources(${program} PRIVATE ${PROJECT_SOURCE_DIR}/branding/utf8.manifest)
    endif()
  endforeach()
endif()
