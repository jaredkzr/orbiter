# [basebuilder] Vulkan.BaseEditView: live base edits seen in the Vulkan client, offscreen
# (Script/Tests/BaseEditView.lua). Passes if the script's checks pass, the client
# rebuilt the edited base's visual and remeshed the terrain after each edit, and the
# session ended normally.
#   cmake -DEXE=<Orbiter> -DROOT=<binary root> -DSCN=<scenario> -P BaseEditView.cmake
set(ENV{ORBITER_VK_OFFSCREEN} 1)
set(ENV{ORBITER_VK_SKY} 0)
set(ENV{ORBITER_VK_FRAMETIME} 0.016)
execute_process(COMMAND ${EXE} -p VulkanClient --scenariox=${SCN} --fixedstep=0.02
	WORKING_DIRECTORY ${ROOT} RESULT_VARIABLE res OUTPUT_QUIET ERROR_QUIET TIMEOUT 400)
set(logfile ${ROOT}/Orbiter.log)
if(DEFINED ENV{ORBITER_LOG})
	set(logfile $ENV{ORBITER_LOG})
endif()
file(READ ${logfile} log)
string(REGEX MATCHALL "VBase rebuilt Edit View" rebuilt "${log}")
list(LENGTH rebuilt nrebuilt)
string(REGEX MATCHALL "terrain: [1-9][0-9]* tiles remeshed" remesh "${log}")
list(LENGTH remesh nremesh)
string(REGEX MATCH "BaseEditView: passed" ok "${log}")
string(REGEX MATCHALL "BaseEditView: FAIL[^\n]*" fails "${log}")
if(NOT res EQUAL 0)
	message("BaseEditView: failed (the session ended with ${res})")
elseif(fails OR NOT ok)
	message("BaseEditView: failed (${fails})")
elseif(nrebuilt LESS 2)
	message("BaseEditView: failed (the base's visual rebuilt ${nrebuilt} times; 2 edits after it was made)")
elseif(nremesh LESS 3)
	message("BaseEditView: failed (terrain remeshed after ${nremesh} edits; 3)")
else()
	message("BaseEditView: passed (${nrebuilt} rebuilt, ${nremesh} remeshes)")
endif()
