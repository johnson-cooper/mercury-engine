# A server and two client processes over real UDP on 127.0.0.1 with 10 percent
# of every side's datagrams dropped. Both clients must end with the server's
# final actor positions. Needs SERVER, CLIENT, FIXTURE and DIR.
file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")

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
