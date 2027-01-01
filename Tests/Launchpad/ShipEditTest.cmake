# [edit] Launchpad.ShipEdit: Orbiter run as a player starts it, with
# Tests/Launchpad/ShipEdit.input on a fresh TestWorlds4 (ORBITER_WORLDS_DIR).
# Fails on Orbiter's exit code, on any "TestInput: FAIL" in its log, or if the
# script did not get to its end.
#   -DEXE=<Orbiter> -DROOT=<build root>
file(REMOVE_RECURSE "${ROOT}/TestWorlds4")
execute_process(
	COMMAND "${EXE}" -p VulkanClient "--fixedstep=0.02"
	WORKING_DIRECTORY "${ROOT}"
	RESULT_VARIABLE res
	OUTPUT_VARIABLE out
	ERROR_VARIABLE out
	TIMEOUT 230)
message ("${out}")
set(fails "")
if (DEFINED ENV{ORBITER_LOG} AND EXISTS "$ENV{ORBITER_LOG}")
	file(STRINGS "$ENV{ORBITER_LOG}" fails REGEX "TestInput: FAIL")
	file(STRINGS "$ENV{ORBITER_LOG}" last REGEX "ShipEdit.input: at its end")
	if (NOT last)
		set(fails "${fails} the script did not get to its end")
	endif()
endif()
file(REMOVE_RECURSE "${ROOT}/TestWorlds4")
if (NOT res EQUAL 0 OR fails)
	message ("ShipEditTest: failed (exit ${res}) ${fails}")
else()
	message ("ShipEditTest: passed")
endif()
