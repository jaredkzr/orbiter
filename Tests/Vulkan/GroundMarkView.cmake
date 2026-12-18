# [basebuilder] M8 Vulkan.GroundMarkView: ground patches and roads drawn, offscreen
# (Script/Tests/GroundMarkView.lua); its frames checked by GroundMarkView.py.
#   cmake -DEXE=<Orbiter> -DROOT=<binary root> -DSCN=<scenario> -DPY=<python> -DCHECK=<py script> -P GroundMarkView.cmake
set(ENV{ORBITER_VK_OFFSCREEN} 1)
set(ENV{ORBITER_VK_SKY} 0)
# (one fixed exposure for every frame, a daylight camera's (EV100 15): the
# frames are compared pixel by pixel; the metered exposure moves as what is
# in view changes)
set(ENV{ORBITER_VK_AUTOEXPOSURE} 0)
set(ENV{ORBITER_MFD_WINDOWS} 0)
foreach(f m0 m1 m2 m3 m4 e0 e1)
	file(REMOVE ${ROOT}/GroundMarkView-${f}.png)
endforeach()
file(REMOVE ${ROOT}/imgui.ini)
execute_process(COMMAND ${EXE} -p VulkanClient --scenariox=${SCN} --fixedstep=0.02
	WORKING_DIRECTORY ${ROOT} RESULT_VARIABLE res OUTPUT_QUIET ERROR_QUIET TIMEOUT 400)
file(REMOVE ${ROOT}/imgui.ini)
set(logfile ${ROOT}/Orbiter.log)
if(DEFINED ENV{ORBITER_LOG})
	set(logfile $ENV{ORBITER_LOG}) # (ctest: each test's log of its own)
endif()
file(READ ${logfile} log)
string(REGEX MATCHALL "GroundMarkView: FAIL[^\n]*" fails "${log}")
if(NOT res EQUAL 0)
	message("GroundMarkView: failed (the session ended with ${res})")
elseif(fails)
	message("GroundMarkView: failed (${fails})")
elseif(NOT EXISTS ${ROOT}/GroundMarkView-e1.png)
	message("GroundMarkView: failed (no frames)")
else()
	execute_process(COMMAND ${PY} -I ${CHECK} ${ROOT} OUTPUT_VARIABLE out RESULT_VARIABLE pres)
	message("${out}")
endif()
