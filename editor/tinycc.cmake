# Builds TinyCC (LGPL-2.1) with the compiler building the editor, into a folder the
# editor ships as "tcc": the program, its headers and its small runtime library.
# It is used unmodified, as a separate program. The commit is from the GitHub mirror
# of https://repo.or.cz/tinycc.git.
set(MERCURY_TINYCC_COMMIT 1ee24ceb4be6d75f8056ab3b23564a2250b824ca)
FetchContent_Declare(tinycc
  GIT_REPOSITORY https://github.com/TinyCC/tinycc.git
  GIT_TAG ${MERCURY_TINYCC_COMMIT}
  SOURCE_SUBDIR does-not-exist) # built by its own scripts, below
FetchContent_MakeAvailable(tinycc)

# It builds in its source tree, so it gets a copy.
set(work ${CMAKE_BINARY_DIR}/tinycc-build)
set(MERCURY_TCC_BUILT ${CMAKE_BINARY_DIR}/tcc)
if(WIN32)
  set(program ${MERCURY_TCC_BUILT}/tcc.exe)
  add_custom_command(OUTPUT ${program}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${tinycc_SOURCE_DIR} ${work}
    # Named with ComSpec: some toolkits put another "cmd" first on PATH.
    COMMAND ${CMAKE_COMMAND} -E chdir ${work}/win32 $ENV{ComSpec} /c ".\\build-tcc.bat -c cl"
    COMMAND ${CMAKE_COMMAND} -E copy ${work}/win32/tcc.exe ${work}/win32/libtcc.dll ${MERCURY_TCC_BUILT}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${work}/win32/include ${MERCURY_TCC_BUILT}/include
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${work}/win32/lib ${MERCURY_TCC_BUILT}/lib
    # So that it can be unpacked into, and run from, a folder of any name.
    COMMAND mt -nologo -manifest ${PROJECT_SOURCE_DIR}/branding/utf8.manifest
            "-outputresource:${program}$<SEMICOLON>1"
    COMMENT "Building TinyCC"
    VERBATIM)
else()
  set(program ${MERCURY_TCC_BUILT}/tcc)
  # Built on one distribution and run on others, so it looks in both library layouts.
  # {B} is the folder given with -B.
  set(multiarch ${CMAKE_C_LIBRARY_ARCHITECTURE})
  if(NOT multiarch)
    set(multiarch x86_64-linux-gnu)
  endif()
  add_custom_command(OUTPUT ${program}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${tinycc_SOURCE_DIR} ${work}
    COMMAND ${CMAKE_COMMAND} -E chdir ${work} sh ./configure --cc=${CMAKE_C_COMPILER}
            "--sysincludepaths={B}/include:/usr/include/${multiarch}:/usr/include"
            "--libpaths={B}:/usr/lib/${multiarch}:/usr/lib64:/usr/lib:/lib/${multiarch}:/lib64:/lib"
            "--crtprefix=/usr/lib/${multiarch}:/usr/lib64:/usr/lib"
    COMMAND ${CMAKE_COMMAND} -E chdir ${work} make tcc libtcc1.a
    COMMAND ${CMAKE_COMMAND} -E make_directory ${MERCURY_TCC_BUILT}/include
    COMMAND ${CMAKE_COMMAND} -E copy ${work}/tcc ${work}/libtcc1.a ${MERCURY_TCC_BUILT}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${work}/include ${MERCURY_TCC_BUILT}/include
    COMMENT "Building TinyCC"
    VERBATIM)
endif()
add_custom_target(mercury_tinycc DEPENDS ${program})
