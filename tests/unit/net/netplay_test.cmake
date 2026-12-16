# A server and two client processes over real UDP on 127.0.0.1 with 10 percent
# of every side's datagrams dropped. Both clients must end with the server's
# final actor positions. Needs SERVER, CLIENT, FIXTURE and DIR.
file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")

function(expect_error program code diagnostic)
  execute_process(
    COMMAND "${program}" --pak "${DIR}/missing.pak" --actor 12345678abcdef01 ${ARGN}
    RESULT_VARIABLE result ERROR_VARIABLE error TIMEOUT 5)
  if(NOT result STREQUAL "${code}" OR NOT error MATCHES "${diagnostic}")
    message(FATAL_ERROR "unexpected result for ${ARGN}: ${result}\n${error}")
  endif()
endfunction()

expect_error("${SERVER}" 2 "usage:" --seed 18446744073709551616)
expect_error("${SERVER}" 2 "usage:" --actor 10000000000000000)
expect_error("${CLIENT}" 2 "usage:" --address 127.0.0.-4294967295)
expect_error("${CLIENT}" 2 "usage:" --port " -1")
expect_error("${CLIENT}" 2 "usage:" --ticks 123junk)
foreach(text IN ITEMS "junk" "1 0 2" "1 0 2 3 4" "1 0x0 1 2 3 4 extra"
                      "1 0x0 32768 0" "4294967296 0" "1 0x10000" "1 0 junk")
  file(WRITE "${DIR}/bad-script.txt" "${text}")
  expect_error("${CLIENT}" 1 "cannot read the script" --script "${DIR}/bad-script.txt")
endforeach()
# A valid final line without a newline reaches PAK loading.
file(WRITE "${DIR}/valid-script.txt" "# comment\n1 0x4000\n3 0 -32767 32767\n4294967295 0 +1 0 -1 0")
expect_error("${CLIENT}" 1 "cannot read .*missing[.]pak" --seed 18446744073709551615
  --script "${DIR}/valid-script.txt")

execute_process(COMMAND "${FIXTURE}" --pak "${DIR}/GAME.PAK" RESULT_VARIABLE result)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "cannot cook the test PAK: ${result}")
endif()

set(common --pak "${DIR}/GAME.PAK" --actor 12345678abcdef01 --loss 10 --ticks 360)
set(client "${CLIENT}" ${common} --port-file "${DIR}/port")
# The commands of one execute_process run side by side.
execute_process(
  COMMAND "${SERVER}" ${common} --seed 7 --port 0 --port-file "${DIR}/port" --result "${DIR}/server.txt"
  COMMAND ${client} --seed 11 --result "${DIR}/client0.txt"
  COMMAND ${client} --seed 13 --result "${DIR}/client1.txt"
  RESULTS_VARIABLE results
  OUTPUT_VARIABLE output
  ERROR_VARIABLE errors
  TIMEOUT 80)
if(NOT results STREQUAL "0;0;0")
  message(FATAL_ERROR "exit codes (server, client, client): ${results}\n${errors}\n${output}")
endif()

foreach(name server client0 client1)
  file(READ "${DIR}/${name}.txt" text)
  message("--- ${name}\n${text}")
  file(STRINGS "${DIR}/${name}.txt" ${name}_state REGEX "^(final|actor) ")
endforeach()

list(LENGTH server_state lines)
if(NOT lines EQUAL 3 OR NOT server_state MATCHES "final tick 360;")
  message(FATAL_ERROR "the server did not report its final state: ${server_state}")
endif()
foreach(name client0 client1)
  if(NOT ${name}_state STREQUAL server_state)
    message(FATAL_ERROR "${name} disagrees\n  server ${server_state}\n  client ${${name}_state}")
  endif()
endforeach()

# Agreement means little if nobody moved: the actors start at x 80 and 160.
if(server_state MATCHES "actor 0 [0-9a-f]+ x 20480 " OR server_state MATCHES "actor 1 [0-9a-f]+ x 40960 ")
  message(FATAL_ERROR "an actor never moved: ${server_state}")
endif()
file(STRINGS "${DIR}/server.txt" slots REGEX "^slot [01] accepted [1-9][0-9]* .* applied [1-9][0-9]*")
list(LENGTH slots lines)
if(NOT lines EQUAL 2)
  message(FATAL_ERROR "a slot applied no command")
endif()

if(EXISTS "/dev/full")
  execute_process(
    COMMAND "${SERVER}" --pak "${DIR}/GAME.PAK" --actor 12345678abcdef01 --port 0
      --port-file "${DIR}/close-port" --wait 1 --ticks 30 --result /dev/full
    COMMAND "${CLIENT}" --pak "${DIR}/GAME.PAK" --actor 12345678abcdef01
      --port-file "${DIR}/close-port" --ticks 30 --result /dev/full
    RESULTS_VARIABLE results ERROR_VARIABLE errors OUTPUT_VARIABLE output TIMEOUT 10)
  string(REGEX MATCHALL "cannot finish writing /dev/full" failures "${errors}")
  list(LENGTH failures failure_count)
  if(NOT results STREQUAL "1;1" OR NOT failure_count EQUAL 2)
    message(FATAL_ERROR "expected both result writes to fail: ${results}\n${errors}\n${output}")
  endif()
endif()
