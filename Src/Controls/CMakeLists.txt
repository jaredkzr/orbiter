# The table of functions and keys, and flying by keys: attitude hold, throttles.
# Pure C++ (no Orbiter API) so it is testable offline; see README.md.

# a copy of the table is built in, for a missing or broken file
set (table ${CMAKE_SOURCE_DIR}/Config/Controls/Functions.cfg)
set_property (DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${table})
file (READ ${table} CONTROLS_TABLE)
configure_file (BuiltIn.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/BuiltIn.cpp @ONLY)

add_library (OrbiterControls STATIC
	Keys.cpp
	Table.cpp
	Flight.cpp
	${CMAKE_CURRENT_BINARY_DIR}/BuiltIn.cpp
)
target_include_directories (OrbiterControls PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties (OrbiterControls PROPERTIES POSITION_INDEPENDENT_CODE ON)
