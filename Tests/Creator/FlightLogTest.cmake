# [flightlog] Creator.FlightLog (Tests/CMakeLists.txt): the flight log of flights
# started from the hangar (Src/Orbiter/Creator/FlightLog.h).
#
# The stack test rocket (Tests/Stacks/StackRocket) is copied to <build>/TestVessels
# as the test's own class, with goals (Tests/Creator/FlightLog/goals.json). Then:
#  1. the hangar flies it from the launch pad, flown by the test's pilot
#     (Script/Tests/FlightLogAscent.lua, ORBITER_CREATOR_FLIGHT_SCRIPT): flight 1 is
#     started over from the test-flight card, flight 2 goes to orbit
#     (Tests/Creator/FlightLog.input); FlightLogCheck.py checks the log;
#  2. the hangar flies on from flight 2's restart point "step-stage1"
#     (ORBITER_CREATOR_FLY_FROM, Tests/Creator/FlightLogResume.input); checked again.
# The ship's folder, its flight scenario and the pilot's files are removed after
# (KEEP=1 keeps them).
#   -DEXE=<Orbiter> -DROOT=<build root> -DSRC=<source root> -DCLASS=<class> -DPYTHON=<python3>
set(dir "${ROOT}/TestVessels/${CLASS}")
set(scratch "${ROOT}/FlightLogTest.phase" "${ROOT}/FlightLogTest.start.lua" "${ROOT}/FlightLogTest.keys.json" "${ROOT}/Scenarios/Creator/${CLASS}.scn")
file(REMOVE_RECURSE "${dir}")
file(REMOVE ${scratch})
foreach(f vessel.def s2core.msh payload.msh petal.msh S1/vessel.def S1/s1core.msh B/vessel.def B/booster.msh)
	if (f MATCHES "\\.def$")
		file(READ "${SRC}/Tests/Stacks/StackRocket/${f}" text)
		string(REPLACE "StackRocket" "${CLASS}" text "${text}")
		file(WRITE "${dir}/${f}" "${text}")
	else()
		get_filename_component(sub "${f}" DIRECTORY)
		file(COPY "${SRC}/Tests/Stacks/StackRocket/${f}" DESTINATION "${dir}/${sub}")
	endif()
endforeach()
file(COPY "${SRC}/Tests/Creator/FlightLog/goals.json" DESTINATION "${dir}/flights")
if (SETUP_ONLY) # (the ship's folder only: screenshot tours)
	return()
endif()

set(failed "")
function(run name input)
	execute_process(
		COMMAND ${CMAKE_COMMAND} -E env ORBITER_KEYS=Orbiter "ORBITER_VK_TEST_INPUT=${input}" ${ARGN} "${EXE}" -p VulkanClient "--fixedstep=0.02"
		WORKING_DIRECTORY "${ROOT}"
		RESULT_VARIABLE res
		OUTPUT_VARIABLE out
		ERROR_VARIABLE out
		TIMEOUT 3000)
	message ("${out}")
	set(fails "")
	if (DEFINED ENV{ORBITER_LOG} AND EXISTS "$ENV{ORBITER_LOG}")
		file(STRINGS "$ENV{ORBITER_LOG}" fails REGEX "TestInput: FAIL|FlightLogTest: (FAIL|ERROR)")
		file(STRINGS "$ENV{ORBITER_LOG}" lines REGEX "TestInput: (PASS|FAIL)|FlightLogTest:|Flight log:|Creator:")
		foreach(l ${lines})
			message ("${l}")
		endforeach()
		file(COPY "$ENV{ORBITER_LOG}" DESTINATION "${ROOT}/Testing/logs/FlightLog.${name}")
	endif()
	if (NOT res EQUAL 0 OR fails)
		set(failed "${failed} ${name}: exit ${res} ${fails};" PARENT_SCOPE)
	endif()
endfunction()

function(checklog)
	execute_process(COMMAND "${PYTHON}" -I "${SRC}/Tests/Creator/FlightLogCheck.py" ${ARGN}
		RESULT_VARIABLE res OUTPUT_VARIABLE out ERROR_VARIABLE out)
	message ("${out}")
	if (NOT res EQUAL 0)
		set(failed "${failed} check ${ARGV0};" PARENT_SCOPE)
	endif()
endfunction()

# 1. Start over, then to orbit
file(WRITE "${ROOT}/FlightLogTest.phase" "ascent")
run(ascent "${SRC}/Tests/Creator/FlightLog.input"
	"ORBITER_CREATOR_HANGAR=${CLASS}" "ORBITER_CREATOR_FLIGHT_SCRIPT=Tests/FlightLogAscent")
checklog(ascent "${dir}/flights" "${ROOT}/FlightLogTest.keys.json")

# 2. on from a restart point
file(WRITE "${ROOT}/FlightLogTest.phase" "resume")
run(resume "${SRC}/Tests/Creator/FlightLogResume.input"
	"ORBITER_CREATOR_HANGAR=${CLASS}" "ORBITER_CREATOR_FLY_FROM=${dir}/flights/2/restart/step-stage1.scn")
checklog(resume "${dir}/flights" "step-stage1")

if (NOT KEEP)
	file(REMOVE_RECURSE "${dir}")
	file(REMOVE ${scratch})
endif()
if (failed)
	message (FATAL_ERROR "FlightLogTest: failed (${failed})")
endif()
message ("FlightLogTest: passed")
