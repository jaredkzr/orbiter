# [basebuilder] Vulkan.BuilderView: the builder mode seen in the Vulkan client, offscreen,
# driven by Tests/Vulkan/BuilderView.input (frames BuilderView-<n>.png in the build tree).
# Passes if the input script's checks pass (the session ends with 0), the frames that made
# the edits were logged (Script/Tests/BuilderView.lua: "BuilderView: edit frame N ms") and
# each took under 50 ms.
#   cmake -DEXE=<Orbiter> -DROOT=<binary root> -DSCN=<scenario> -DINPUT=<input script> -P BuilderView.cmake
set(ENV{ORBITER_VK_OFFSCREEN} 1)
set(ENV{ORBITER_VK_SKY} 0)
set(ENV{ORBITER_MFD_WINDOWS} 0)
set(ENV{ORBITER_VK_TEST_INPUT} ${INPUT})
execute_process(COMMAND ${EXE} -p VulkanClient --scenariox=${SCN} --fixedstep=0.02
	WORKING_DIRECTORY ${ROOT} RESULT_VARIABLE res OUTPUT_QUIET ERROR_QUIET TIMEOUT 400)
set(logfile ${ROOT}/Orbiter.log)
if(DEFINED ENV{ORBITER_LOG})
	set(logfile $ENV{ORBITER_LOG}) # (ctest: each test's log of its own)
endif()
if(DEFINED ENV{ORBITER_LOG})
	set(logfile $ENV{ORBITER_LOG})
endif()
file(READ ${logfile} log)
string(REGEX MATCHALL "TestInput: FAIL[^\n]*" fails "${log}")
string(REGEX MATCHALL "BuilderView: edit frame [0-9.]+ ms" frames "${log}")
list(LENGTH frames nframes)
set(slow "")
foreach(f ${frames})
	string(REGEX MATCH "([0-9]+)\\.[0-9]+ ms" m "${f}")
	if(NOT CMAKE_MATCH_1 LESS 50)
		string(APPEND slow " ${CMAKE_MATCH_1} ms;")
	endif()
endforeach()
if(NOT res EQUAL 0 OR fails)
	message("BuilderView: failed (the session ended with ${res}; ${fails})")
elseif(nframes LESS 2)
	message("BuilderView: failed (${nframes} edit frames logged; 2 edits)")
elseif(slow)
	message("BuilderView: failed (edit frames over 50 ms:${slow})")
else()
	message("BuilderView: passed (${nframes} edit frames: ${frames})")
endif()
