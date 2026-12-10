# [basebuilder] Launchpad.Worlds: Orbiter run with Tests/Launchpad/Worlds.input on
# a fresh TestWorlds2 (ORBITER_WORLDS_DIR). Fails on Orbiter's exit code or on any
# "TestInput: FAIL" in its log (ORBITER_LOG: each session has its own count).
#   -DEXE=<Orbiter> -DROOT=<build root>
file(REMOVE_RECURSE "${ROOT}/TestWorlds2")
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
endif()
file(REMOVE_RECURSE "${ROOT}/TestWorlds2")
if (NOT res EQUAL 0 OR fails)
	message ("WorldsTest: failed (exit ${res}) ${fails}")
else()
	message ("WorldsTest: passed")
endif()
