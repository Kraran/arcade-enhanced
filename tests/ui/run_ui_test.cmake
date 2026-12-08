# Runs one UI test: the program in a fresh folder of its own (its roms, save
# and captures folders are made next to it, never in the build folder), with
# a test input script (AE_TEST_INPUT) and its log in a file (AE_TEST_LOG),
# then checks the log.
#
#   cmake -DEXE=<arcade_enhanced> -DSCRIPT=<test.txt> -DWORK=<folder> -P run_ui_test.cmake
#
# The expectations are in the script itself, on lines starting with "#":
#   # expect TEXT       the log has a line containing TEXT
#   # reject TEXT       no line of the log contains TEXT
#   # file NAME         WORK/NAME exists after the run (a capture...)
#   # filetext NAME TEXT  WORK/NAME contains TEXT (a saved setting...)
# The settings start from save/settings.ini with language=fr (French is the
# language of the keys), so that the labels do not depend on the machine.
foreach(v EXE SCRIPT WORK)
    if(NOT DEFINED ${v})
        message(FATAL_ERROR "run_ui_test.cmake: ${v} missing")
    endif()
endforeach()

file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}/save")
get_filename_component(exe_name "${EXE}" NAME)
file(COPY "${EXE}" DESTINATION "${WORK}")
file(WRITE "${WORK}/save/settings.ini" "language=fr\n")
set(log "${WORK}/log.txt")

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "AE_TEST_INPUT=${SCRIPT}" "AE_TEST_LOG=${log}" SDL_AUDIODRIVER=dummy
            "${WORK}/${exe_name}"
    WORKING_DIRECTORY "${WORK}"
    RESULT_VARIABLE rc
    OUTPUT_VARIABLE out
    ERROR_VARIABLE out
    TIMEOUT 90)

if(EXISTS "${log}")
    file(STRINGS "${log}" lines ENCODING UTF-8)
else()
    set(lines "")
endif()
set(failed "")
if(NOT rc EQUAL 0)
    string(APPEND failed "exit code: ${rc}\n")
endif()

file(STRINGS "${SCRIPT}" spec ENCODING UTF-8 REGEX "^# (expect|reject|file|filetext) ")
foreach(s IN LISTS spec)
    string(REGEX REPLACE "^# (expect|reject|file|filetext) (.*)$" "\\1" kind "${s}")
    string(REGEX REPLACE "^# (expect|reject|file|filetext) (.*)$" "\\2" text "${s}")
    if(kind STREQUAL "filetext")
        string(REGEX REPLACE "^([^ ]+) (.*)$" "\\1" name "${text}")
        string(REGEX REPLACE "^([^ ]+) (.*)$" "\\2" want "${text}")
        set(content "")
        if(EXISTS "${WORK}/${name}")
            file(READ "${WORK}/${name}" content)
        endif()
        string(FIND "${content}" "${want}" at)
        if(at EQUAL -1)
            string(APPEND failed "${name} does not contain: ${want}\n")
        endif()
        continue()
    endif()
    if(kind STREQUAL "file")
        if(NOT EXISTS "${WORK}/${text}")
            string(APPEND failed "missing file: ${text}\n")
        endif()
        continue()
    endif()
    set(found FALSE)
    foreach(l IN LISTS lines)
        string(FIND "${l}" "${text}" at)
        if(NOT at EQUAL -1)
            set(found TRUE)
            break()
        endif()
    endforeach()
    if(kind STREQUAL "expect" AND NOT found)
        string(APPEND failed "not in the log: ${text}\n")
    elseif(kind STREQUAL "reject" AND found)
        string(APPEND failed "in the log, but should not be: ${text}\n")
    endif()
endforeach()

if(failed)
    string(REPLACE ";" "\n" all "${lines}")
    message("---- log ----\n${all}\n---- output ----\n${out}")
    message(FATAL_ERROR "UI test ${SCRIPT}:\n${failed}")
endif()
message(STATUS "UI test passed: ${SCRIPT}")
