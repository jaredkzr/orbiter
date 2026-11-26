# Creator mode's input tests (Tests/Creator/*.input, run by Tests/CMakeLists.txt):
# a ship's folder in <build>/TestVessels made fresh (from FIXTURE, a folder of
# Tests/Creator, or nothing: the test makes it), Orbiter run with the input
# script, the folder and the ship's flight scenario removed after.
#   -DEXE=<Orbiter> -DROOT=<build root> -DINPUT=<script> -DCLASS=<ship's class> [-DFIXTURE=<folder>]
set(dir "${ROOT}/TestVessels/${CLASS}")
file(REMOVE_RECURSE "${dir}")
file(REMOVE "${ROOT}/Scenarios/Creator/${CLASS}.scn")
if (FIXTURE)
	file(COPY "${FIXTURE}/" DESTINATION "${dir}")
endif()
execute_process(
	COMMAND "${EXE}" -p VulkanClient "--fixedstep=0.02"
	WORKING_DIRECTORY "${ROOT}"
	RESULT_VARIABLE res
	OUTPUT_VARIABLE out
	ERROR_VARIABLE out
	TIMEOUT 280)
message ("${out}")
file(REMOVE_RECURSE "${dir}")
file(REMOVE "${ROOT}/Scenarios/Creator/${CLASS}.scn")
if (NOT res EQUAL 0)
	message (FATAL_ERROR "CreatorTest: failed (${res})")
endif()
message ("CreatorTest: passed")
