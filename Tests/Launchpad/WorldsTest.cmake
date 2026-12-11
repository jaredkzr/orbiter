# [basebuilder] Launchpad.Worlds: Orbiter run with Tests/Launchpad/Worlds.input on
# a fresh TestWorlds2 (ORBITER_WORLDS_DIR). Fails on Orbiter's exit code or on any
# "TestInput: FAIL" in its log (ORBITER_LOG: each session has its own count).
# Two worlds there first: the template WNone (a save with no ship left) and a
# copy of it made by hand (WNone copy: the same Name). The exit save's picture
# is taken before its session closes (not of the launcher after it).
#   -DEXE=<Orbiter> -DROOT=<build root> -DTEMPLATES=<Tests/Worlds/Templates>
file(REMOVE_RECURSE "${ROOT}/TestWorlds2")
file(COPY "${TEMPLATES}/WNone" DESTINATION "${ROOT}/TestWorlds2")
file(COPY "${TEMPLATES}/WNone/" DESTINATION "${ROOT}/TestWorlds2/WNone copy")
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
	# (the exit save's picture: saved before the world's session closed)
	file(READ "$ENV{ORBITER_LOG}" log)
	string(FIND "${log}" "World: Input World (" w)
	if (w LESS 0)
		set(fails "${fails} no Input World session")
	else()
		string(SUBSTRING "${log}" ${w} -1 log)
		string(FIND "${log}" "**** Closing simulation session" c)
		string(FIND "${log}" "saved frame TestWorlds2/Input World/Saves/autosave-0001.jpg" p)
		if (p LESS 0 OR c LESS 0 OR p GREATER c)
			set(fails "${fails} exit picture not of the session (picture at ${p}, close at ${c})")
		endif()
	endif()
endif()
file(REMOVE_RECURSE "${ROOT}/TestWorlds2")
if (NOT res EQUAL 0 OR fails)
	message ("WorldsTest: failed (exit ${res}) ${fails}")
else()
	message ("WorldsTest: passed")
endif()
