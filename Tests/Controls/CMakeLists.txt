# The table of functions and keys (Src/Controls), the ships' files and flying by keys: pure library tests.
# reactions.py records what each ship does at every key (it needs the game; not run by ctest).
foreach (name Controls.Table Controls.Flight)
	add_executable (${name} ${name}.cpp)
	target_compile_definitions (${name} PRIVATE SOURCE="${CMAKE_SOURCE_DIR}")
	target_link_libraries (${name} OrbiterControls Catch2::Catch2WithMain)
	add_test (NAME ${name} COMMAND $<TARGET_FILE:${name}>)
endforeach ()
