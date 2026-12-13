# Vulkan.SkyJumpView: the camera jumps to another star system in the frame a ship is
# launched there, with the galaxy sky on (Script/Tests/SkyJumpView.lua). Passes if the
# frames go on after the jump and the session ends normally; a GPU deadlock ends in
# the timeout.
#   cmake -DEXE=<Orbiter> -DROOT=<binary root> -DSCN=<scenario> -P SkyJumpView.cmake
set(ENV{ORBITER_VK_OFFSCREEN} 1)
set(ENV{ORBITER_VK_SKY} 1)
execute_process(COMMAND ${EXE} -p VulkanClient --scenariox=${SCN} --fixedstep=0.02
	WORKING_DIRECTORY ${ROOT} RESULT_VARIABLE res OUTPUT_QUIET ERROR_QUIET TIMEOUT 120)
set(logfile ${ROOT}/Orbiter.log)
if(DEFINED ENV{ORBITER_LOG})
	set(logfile $ENV{ORBITER_LOG}) # (ctest: each test's log of its own)
endif()
file(READ ${logfile} log)
string(REGEX MATCH "SkyJumpView: passed" ok "${log}")
string(REGEX MATCHALL "SkyJumpView: frame [0-9]+" frames "${log}")
set(last "none")
if(frames)
	list(GET frames -1 last)
endif()
if(NOT res EQUAL 0)
	message("SkyJumpView: failed (the session ended with ${res}; last: ${last})")
elseif(NOT ok)
	message("SkyJumpView: failed (no pass line)")
else()
	message("SkyJumpView: passed")
endif()
