# Creator mode's input tests (Tests/Creator/*.input, run by Tests/CMakeLists.txt):
# a ship's folder in <build>/TestVessels made fresh (from FIXTURE, a folder of
# Tests/Creator, or nothing: the test makes it), Orbiter run with the input
# script, the folder and the ship's flight scenario removed after. The test
# fails on Orbiter's exit code or on any "TestInput: FAIL" in its log
# (ORBITER_LOG): a script spanning sessions (hangar, flight, launchpad) has a
# new interpreter, and a new count of failures, in each.
#   -DEXE=<Orbiter> -DROOT=<build root> -DCLASS=<ship's class> [-DFIXTURE=<folder>] [-DWINDOW=<w>x<h>]
#   [-DFIXTURE_CLASS=<class>]: the fixture's definitions name this class (and its members <class>/...): renamed CLASS
#   in the copy (a ship another test flies, copied under the test's own class: its folder never touched)
set(dir "${ROOT}/TestVessels/${CLASS}")
file(REMOVE_RECURSE "${dir}")
file(REMOVE "${ROOT}/Scenarios/Creator/${CLASS}.scn")
if (FIXTURE)
	file(COPY "${FIXTURE}/" DESTINATION "${dir}")
	if (FIXTURE_CLASS)
		file(GLOB_RECURSE defs "${dir}/*vessel.def")
		foreach(d ${defs})
			file(READ "${d}" t)
			string(REPLACE "\"${FIXTURE_CLASS}" "\"${CLASS}" t "${t}")
			file(WRITE "${d}" "${t}")
		endforeach()
	endif()
endif()
# [layout19] -DWINDOW=<w>x<h>: the window's size for this run (ORBITER_WINDOW, read by the Vulkan client;
# Orbiter.cfg is never touched)
if (WINDOW)
	set(ENV{ORBITER_WINDOW} "${WINDOW}")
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
if (NOT res EQUAL 0 OR fails)
	message (FATAL_ERROR "CreatorTest: failed (exit ${res}; ${fails})")
endif()
message ("CreatorTest: passed")
