# DeltaGlider V: the nuclear Delta-glider and the first ship flown by the ship
# systems engine (Src/Systems). Until its own hull it uses the stock DG's mesh.

set(CONFIG_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Config)
set(DG_MESH ${CMAKE_SOURCE_DIR}/Src/Vessel/DeltaGlider/Meshes/deltaglider_ns.msh)

add_library(DeltaGliderV SHARED
	DeltaGliderV.cpp
	SystemsMfd.cpp
	${VESSEL_COMMON_DIR}/SystemsHost.cpp
	${VESSEL_COMMON_DIR}/SystemsEnv.cpp
)

set_target_properties(DeltaGliderV PROPERTIES FOLDER Vessels)

target_include_directories(DeltaGliderV
	PUBLIC ${ORBITER_SOURCE_SDK_INCLUDE_DIR}
	PUBLIC ${VESSEL_COMMON_DIR}
	PUBLIC ${CMAKE_CURRENT_BINARY_DIR}                 # meshres.h
)

target_link_libraries(DeltaGliderV
	${ORBITER_LIB}
	${ORBITER_SDK_LIB}
	OrbiterSystems
)

# the DG mesh's group labels, into this module's own build dir
add_custom_command(OUTPUT meshres.h
	COMMAND ${ORBITER_TOOL_MESHC} /I ${DG_MESH} /P - /O meshres.h
	DEPENDS ${DG_MESH}
)
add_custom_target(DeltaGliderV_Prerequisites DEPENDS meshres.h)
add_dependencies(DeltaGliderV_Prerequisites meshc)
set_target_properties(DeltaGliderV_Prerequisites PROPERTIES FOLDER Vessels)

add_custom_command(
	TARGET DeltaGliderV PRE_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_directory ${CONFIG_SOURCE_DIR}/ ${CMAKE_BINARY_DIR}/Config
)

add_dependencies(DeltaGliderV
	${OrbiterTgt}
	Orbitersdk
	DeltaGlider                                       # its mesh and textures
	DeltaGliderV_Prerequisites
)

install(TARGETS DeltaGliderV
	RUNTIME DESTINATION ${ORBITER_INSTALL_MODULE_DIR}
	LIBRARY DESTINATION ${ORBITER_INSTALL_MODULE_DIR}
)
install(DIRECTORY ${CONFIG_SOURCE_DIR}/
	DESTINATION ${ORBITER_INSTALL_ROOT_DIR}/Config
)
