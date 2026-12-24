# A person inside (later perhaps outside) a ship: solids, moving among them, things to use. Pure C++ (no Orbiter API):
# a ship gives its rooms and doors, turns keys into wishes and puts the camera at the eye; see README.md.
add_library(OrbiterPerson STATIC
	Solids.cpp
	Mover.cpp
	Loose.cpp
	Things.cpp
)
target_include_directories(OrbiterPerson PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(OrbiterPerson PROPERTIES POSITION_INDEPENDENT_CODE ON)
