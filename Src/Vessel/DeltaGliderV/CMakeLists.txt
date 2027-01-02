# DeltaGlider V: the nuclear Delta-glider and the first ship flown by the ship
# systems engine (Src/Systems). Its hull: Meshes/DeltaGliderV/dgvb.msh and DgvHull.h
# (written from the Blender model in Utils/VesselKit/DeltaGliderV/blender).

set(CONFIG_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Config)

add_library(DeltaGliderV SHARED
	DeltaGliderV.cpp
	DgvCockpit.cpp
	DgvCockpitPages.cpp
	SystemsMfd.cpp
	DgvCameras.cpp
	DgvPayloadWindow.cpp
	DgvWarpDrive.cpp
	DgvWarpTrip.cpp
	DgvGimbalPanel.cpp
	DgvRoam.cpp
	DgvLoose.cpp
	DgvFit.cpp
	DgvKnee.cpp
	DgvComfort.cpp
	DgvSafety.cpp
	DgvHint.cpp
	${VESSEL_COMMON_DIR}/SystemsHost.cpp
	${VESSEL_COMMON_DIR}/SystemsEnv.cpp
)

set_target_properties(DeltaGliderV PROPERTIES FOLDER Vessels)

target_include_directories(DeltaGliderV
	PUBLIC ${ORBITER_SOURCE_SDK_INCLUDE_DIR}
	PUBLIC ${VESSEL_COMMON_DIR}
)

target_link_libraries(DeltaGliderV
	${ORBITER_LIB}
	${ORBITER_SDK_LIB}
	OrbiterSystems
	OrbiterPerson
)

# a changed config file links the module again, which copies them all (below)
file(GLOB_RECURSE DGV_CONFIG_FILES CONFIGURE_DEPENDS ${CONFIG_SOURCE_DIR}/*)
set_property(TARGET DeltaGliderV APPEND PROPERTY LINK_DEPENDS ${DGV_CONFIG_FILES})

add_custom_command(
	TARGET DeltaGliderV PRE_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory ${CONFIG_SOURCE_DIR}/ ${CMAKE_BINARY_DIR}/Config
)

add_dependencies(DeltaGliderV
	${OrbiterTgt}
	Orbitersdk
)

# the bay's payloads: a class each (Config/Vessels/DGV_*.cfg), one module
add_library(DgvPayload SHARED DgvPayload.cpp DgvSatellite.cpp DgvWarpRing.cpp ${VESSEL_COMMON_DIR}/SystemsHost.cpp ${VESSEL_COMMON_DIR}/SystemsEnv.cpp ${VESSEL_COMMON_DIR}/SystemsHostMfd.cpp)
set_target_properties(DgvPayload PROPERTIES FOLDER Vessels)
target_include_directories(DgvPayload PUBLIC ${ORBITER_SOURCE_SDK_INCLUDE_DIR} ${VESSEL_COMMON_DIR})
target_link_libraries(DgvPayload ${ORBITER_LIB} ${ORBITER_SDK_LIB} OrbiterSystems)
add_dependencies(DgvPayload ${OrbiterTgt} Orbitersdk)
add_dependencies(DeltaGliderV DgvPayload)

install(TARGETS DeltaGliderV DgvPayload
	RUNTIME DESTINATION ${ORBITER_INSTALL_MODULE_DIR}
	LIBRARY DESTINATION ${ORBITER_INSTALL_MODULE_DIR}
)
install(DIRECTORY ${CONFIG_SOURCE_DIR}/
	DESTINATION ${ORBITER_INSTALL_ROOT_DIR}/Config
)
