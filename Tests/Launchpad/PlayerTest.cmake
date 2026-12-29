# [start] Launchpad.Player: Orbiter run as a player starts it, with
# Tests/Launchpad/Player.input on a fresh TestWorlds3 (ORBITER_WORLDS_DIR), an
# old world (no Format) in it. Fails on Orbiter's exit code, on any
# "TestInput: FAIL" in its log, or if the script did not get to its end.
#   -DEXE=<Orbiter> -DROOT=<build root> -DTEMPLATES=<Tests/Worlds/Templates>
file(REMOVE_RECURSE "${ROOT}/TestWorlds3")
file(COPY "${TEMPLATES}/WTest/" DESTINATION "${ROOT}/TestWorlds3/Old world")
file(WRITE "${ROOT}/TestWorlds3/Old world/world.cfg" "Name = Old world\nCreated = 2026-12-09 12:00\n")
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
	file(STRINGS "$ENV{ORBITER_LOG}" last REGEX "Player.input: at its end")
	if (NOT last)
		set(fails "${fails} the script did not get to its end")
	endif()
endif()
if (NOT EXISTS "${ROOT}/TestWorlds3/Old world/Saves/start.scn")
	set(fails "${fails} the old world was touched")
endif()
file(READ "${ROOT}/TestWorlds3/Player.cfg" state)
if (NOT state MATCHES "World = My world\n" OR NOT state MATCHES "Opening = FALSE")
	set(fails "${fails} Player.cfg: ${state}")
endif()
file(REMOVE_RECURSE "${ROOT}/TestWorlds3")
if (NOT res EQUAL 0 OR fails)
	message ("PlayerTest: failed (exit ${res}) ${fails}")
else()
	message ("PlayerTest: passed")
endif()
