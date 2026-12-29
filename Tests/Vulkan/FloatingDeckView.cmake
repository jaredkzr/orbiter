# [basebuilder] M7 Vulkan.FloatingDeckView: a floating base over Jupiter seen from
# within its cloud decks, offscreen (Tests/Vulkan/FloatingDeckView.input); the two
# frames compared by FloatingDeckView.py.
#   cmake -DEXE=<Orbiter> -DROOT=<binary root> -DSCN=<scenario> -DINPUT=<input> -DPY=<python> -DCHECK=<py script> -P FloatingDeckView.cmake
set(ENV{ORBITER_VK_OFFSCREEN} 1)
set(ENV{ORBITER_VK_SKY} 0)
set(ENV{ORBITER_MFD_WINDOWS} 0)
set(ENV{ORBITER_KEYS} Orbiter)
set(ENV{ORBITER_VK_TEST_INPUT} ${INPUT})
file(REMOVE ${ROOT}/FloatingDeckView-0.png ${ROOT}/FloatingDeckView-1.png ${ROOT}/imgui.ini)
execute_process(COMMAND ${EXE} -p VulkanClient --scenariox=${SCN} --fixedstep=0.02
	WORKING_DIRECTORY ${ROOT} RESULT_VARIABLE res OUTPUT_QUIET ERROR_QUIET TIMEOUT 300)
file(REMOVE ${ROOT}/imgui.ini)
if(NOT res EQUAL 0)
	message("FloatingDeckView: failed (the session ended with ${res})")
elseif(NOT EXISTS ${ROOT}/FloatingDeckView-1.png)
	message("FloatingDeckView: failed (no frames)")
else()
	execute_process(COMMAND ${PY} -I ${CHECK} ${ROOT} OUTPUT_VARIABLE out RESULT_VARIABLE pres)
	message("${out}")
endif()
