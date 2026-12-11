# [basebuilder] Scenario.WorldExitCheck: the session of Scenario.WorldExitTest
# ended normally (--maxframes) and its exit save went into its world.
set(save "${WORLD}/Saves/autosave-0001.scn")
if(NOT EXISTS "${save}")
	message(FATAL_ERROR "WorldExitCheck: FAIL no exit autosave ${save}")
endif()
file(READ "${save}" text)
if(NOT text MATCHES "KIND autosave" OR NOT text MATCHES "WS-1:WorldShip")
	message(FATAL_ERROR "WorldExitCheck: FAIL the exit save is not a world autosave with its ships")
endif()
if(NOT EXISTS "${WORLD}/ShipDefs")
	message(FATAL_ERROR "WorldExitCheck: FAIL no design snapshot")
endif()
message(STATUS "WorldExitCheck: PASS exit autosave written")
