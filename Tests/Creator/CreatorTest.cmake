# Creator mode's input tests (Tests/Creator/*.input, run by Tests/CMakeLists.txt):
# a ship's folder in <build>/TestVessels made fresh (from FIXTURE, a folder of
# Tests/Creator, or nothing: the test makes it), Orbiter run with the input
# script, the folder and the ship's flight scenario removed after. The test
# fails on Orbiter's exit code or on any "TestInput: FAIL" in its log
# (ORBITER_LOG): a script spanning sessions (hangar, flight, launchpad) has a
# new interpreter, and a new count of failures, in each.
#   -DEXE=<Orbiter> -DROOT=<build root> -DCLASS=<ship's class> [-DFIXTURE=<folder>] [-DWINDOW=<w>x<h>]
set(dir "${ROOT}/TestVessels/${CLASS}")
file(REMOVE_RECURSE "${dir}")
file(REMOVE "${ROOT}/Scenarios/Creator/${CLASS}.scn")
if (FIXTURE)
	file(COPY "${FIXTURE}/" DESTINATION "${dir}")
endif()
# [layout19] -DWINDOW=<w>x<h>: the window's size for this run (Orbiter.cfg's, put back after)
if (WINDOW)
	string(REGEX MATCH "^([0-9]+)x([0-9]+)$" _m "${WINDOW}")
	set(cfg "${ROOT}/Orbiter.cfg")
	file(READ "${cfg}" cfgWas)
	string(REGEX REPLACE "WindowWidth = [0-9]+" "WindowWidth = ${CMAKE_MATCH_1}" cfgNew "${cfgWas}")
	string(REGEX REPLACE "WindowHeight = [0-9]+" "WindowHeight = ${CMAKE_MATCH_2}" cfgNew "${cfgNew}")
	file(WRITE "${cfg}" "${cfgNew}")
endif()
execute_process(
	COMMAND "${EXE}" -p VulkanClient "--fixedstep=0.02"
	WORKING_DIRECTORY "${ROOT}"
	RESULT_VARIABLE res
	OUTPUT_VARIABLE out
	ERROR_VARIABLE out
	TIMEOUT 280)
message ("${out}")
set(fails "")
if (DEFINED ENV{ORBITER_LOG} AND EXISTS "$ENV{ORBITER_LOG}")
	file(STRINGS "$ENV{ORBITER_LOG}" fails REGEX "TestInput: FAIL")
	file(STRINGS "$ENV{ORBITER_LOG}" passes REGEX "TestInput: (PASS|FAIL)|Creator:")
	foreach(l ${passes})
		message ("${l}")
	endforeach()
endif()
file(REMOVE_RECURSE "${dir}")
file(REMOVE "${ROOT}/Scenarios/Creator/${CLASS}.scn")
if (WINDOW)
	file(WRITE "${cfg}" "${cfgWas}")
endif()
if (NOT res EQUAL 0 OR fails)
	message (FATAL_ERROR "CreatorTest: failed (exit ${res}; ${fails})")
endif()
message ("CreatorTest: passed")
