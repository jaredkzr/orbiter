# Ship systems engine: electrical, thermal, cabin air, stores, alerts.
# Pure C++ (no Orbiter API) so it is testable offline; see Doc/Systems.md.
add_library(OrbiterSystems STATIC
	Description.cpp
	Stores.cpp
	Electrical.cpp
	Thermal.cpp
	Cabin.cpp
	Alerts.cpp
	ShipSystems.cpp
	PayloadBay.cpp
	Airlock.cpp
)
target_include_directories(OrbiterSystems
	PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
	PRIVATE ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json
)
set_target_properties(OrbiterSystems PROPERTIES POSITION_INDEPENDENT_CODE ON)
