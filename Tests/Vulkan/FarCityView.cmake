# Vulkan.FarCityView: a start on the Moon, then a switch to a ship at the Cape: the
# cities' buildings far off are made and drawn (Script/Tests/FarCityView.lua). Passes
# if they are, a ray tracing structure was made on the Moon (where the GPU has them)
# and the session ends normally.
#   cmake -DEXE=<Orbiter> -DROOT=<binary root> -DSCN=<scenario> -P FarCityView.cmake
set(ENV{ORBITER_VK_OFFSCREEN} 1)
set(ENV{ORBITER_VK_SKY} 0)
set(ENV{ORBITER_VK_PROFILE} 1)
execute_process(COMMAND ${EXE} -p VulkanClient --scenariox=${SCN} --fixedstep=0.02
	WORKING_DIRECTORY ${ROOT} RESULT_VARIABLE res OUTPUT_QUIET ERROR_QUIET TIMEOUT 100)
set(logfile ${ROOT}/Orbiter.log)
if(DEFINED ENV{ORBITER_LOG})
	set(logfile $ENV{ORBITER_LOG}) # (ctest: each test's log of its own)
endif()
file(READ ${logfile} log)
string(REGEX MATCHALL "FarCityView: [^\n\r]*" lines "${log}")
string(REPLACE ";" "\n  " lines "${lines}")
message("  ${lines}")
string(REGEX MATCH "FarCityView: passed" ok "${log}")
if(NOT res EQUAL 0)
	message("FarCityView: failed (the session ended with ${res})")
elseif(NOT ok)
	message("FarCityView: failed (no pass line)")
else()
	message("FarCityView: passed")
endif()
