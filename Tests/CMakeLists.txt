Include(FetchContent)

FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG        v3.7.1
)

# Link the test framework statically (BUILD_SHARED_LIBS is enabled globally by
# cmake/tracy.cmake). Catch2WithMain provides main(), which must be part of the
# test executable.
set(BUILD_SHARED_LIBS OFF)
FetchContent_MakeAvailable(Catch2)

# Utility function
function(add_test_file test_name)
	add_executable(${test_name} "${test_name}.cpp")

	set_target_properties( ${test_name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}" )
	if (ORBITER_HEADLESS)
		set_target_properties( ${test_name} PROPERTIES INSTALL_RPATH "$ORIGIN" )
	endif()

	target_include_directories(${test_name}
		PRIVATE ${ORBITER_SOURCE_SDK_INCLUDE_DIR}
		PRIVATE ${MODULE_COMMON_DIR}
		PRIVATE ${ORBITER_SOURCE_ROOT_DIR}/Src/Module/LuaScript/LuaInterpreter
	)

	target_link_libraries(${test_name}
		${ORBITER_LIB}
		${ORBITER_SDK_LIB}
		lua::lib
		LuaInterpreter
		Catch2::Catch2WithMain
	)

	add_dependencies(${test_name}
		${OrbiterTgt}
		Orbitersdk
		LuaInterpreter
	)

	add_test( 
		NAME ${test_name} 
		COMMAND $<TARGET_FILE:${test_name}>
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(${test_name} PROPERTIES TIMEOUT 30)
endfunction()

# Register unit tests
add_test_file(Lua.Interpreter)

# Convex geometry for collisions: compiled into the test (no Orbiter
# dependencies but the vector maths)
add_executable(Collision.Geometry Collision.Geometry.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/ConvexGeometry.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/ConvexDecomposition.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Collision.Geometry PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Collision.Geometry Catch2::Catch2WithMain)
set_target_properties(Collision.Geometry PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Collision.Geometry COMMAND $<TARGET_FILE:Collision.Geometry>)
set_tests_properties(Collision.Geometry PROPERTIES TIMEOUT 60)

# [basebuilder] A scenario's BEGIN_BASES section (Src/Orbiter/BaseDoc.h)
# Ship systems engine (Src/Systems): pure library tests, fixtures in Tests/Systems
function(add_systems_test name)
	add_executable(${name} ${name}.cpp)
	target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/Src/Systems)
	target_compile_definitions(${name} PRIVATE SYSTEMS_FIXTURES="${CMAKE_SOURCE_DIR}/Tests/Systems")
	target_compile_definitions(${name} PRIVATE DGV_SYSTEMS="${CMAKE_SOURCE_DIR}/Src/Vessel/DeltaGliderV/Config/DeltaGliderV/systems.json"
		DGV_SATELLITE="${CMAKE_SOURCE_DIR}/Src/Vessel/DeltaGliderV/Config/DeltaGliderV/Systems/satellite.json")
	target_link_libraries(${name} OrbiterSystems Catch2::Catch2WithMain)
	set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
	add_test(NAME ${name} COMMAND $<TARGET_FILE:${name}>)
	set_tests_properties(${name} PROPERTIES TIMEOUT 30)
endfunction()
add_systems_test(Systems.Description)
add_systems_test(Systems.Stores)
add_systems_test(Systems.Satellite)
add_systems_test(Systems.Electrical)
add_systems_test(Systems.Thermal)
add_systems_test(Systems.Cabin)
add_systems_test(Systems.Alerts)
add_systems_test(Systems.Ship)
add_systems_test(Systems.LongRun)
add_systems_test(Systems.Reactor)
add_systems_test(Systems.Airlock)
add_systems_test(Systems.PayloadBay)
target_compile_definitions(Systems.PayloadBay PRIVATE DGV_PAYLOADS="${CMAKE_SOURCE_DIR}/Src/Vessel/DeltaGliderV/Config/DeltaGliderV/Payloads")
# the DeltaGlider V's warp drive as the ship works it (DgvWarpDrive: no Orbiter), on its systems
add_systems_test(DGV.WarpDrive)
target_sources(DGV.WarpDrive PRIVATE ${CMAKE_SOURCE_DIR}/Src/Vessel/DeltaGliderV/DgvWarpDrive.cpp)
target_include_directories(DGV.WarpDrive PRIVATE ${CMAKE_SOURCE_DIR}/Src/Vessel/DeltaGliderV)
target_compile_definitions(DGV.WarpDrive PRIVATE DGV_PAYLOADS="${CMAKE_SOURCE_DIR}/Src/Vessel/DeltaGliderV/Config/DeltaGliderV/Payloads")
# moving about in first person (Src/Person): alone, and in the DeltaGlider V's rooms as they are drawn
foreach(name Person.Mover Person.Cabin Person.Loose)
	add_executable(${name} ${name}.cpp)
	target_include_directories(${name} PRIVATE ${ORBITER_SOURCE_SDK_INCLUDE_DIR} ${CMAKE_SOURCE_DIR}/Src/Vessel/DeltaGliderV)
	target_compile_definitions(${name} PRIVATE DGV_MESHES="${CMAKE_SOURCE_DIR}/Meshes/DeltaGliderV")
	target_link_libraries(${name} OrbiterPerson Catch2::Catch2WithMain)
	set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
	add_test(NAME ${name} COMMAND $<TARGET_FILE:${name}>)
	set_tests_properties(${name} PROPERTIES TIMEOUT 120)
endforeach()
# the vessel-side host helpers (Src/Vessel/Common/SystemsEnv: no Orbiter)
add_executable(Systems.HostEnv Systems.HostEnv.cpp ${CMAKE_SOURCE_DIR}/Src/Vessel/Common/SystemsEnv.cpp)
target_include_directories(Systems.HostEnv PRIVATE ${CMAKE_SOURCE_DIR}/Src/Vessel/Common)
target_link_libraries(Systems.HostEnv Catch2::Catch2WithMain)
set_target_properties(Systems.HostEnv PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Systems.HostEnv COMMAND $<TARGET_FILE:Systems.HostEnv>)
set_tests_properties(Systems.HostEnv PROPERTIES TIMEOUT 30)

# [dgv] the DG-V's engine bells: heat and light (no Orbiter)
add_executable(DGV.Glow DGV.Glow.cpp)
target_include_directories(DGV.Glow PRIVATE ${CMAKE_SOURCE_DIR}/Src/Vessel/DeltaGliderV)
target_link_libraries(DGV.Glow Catch2::Catch2WithMain)
set_target_properties(DGV.Glow PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME VesselKit.DGVGlow COMMAND $<TARGET_FILE:DGV.Glow>)
set_tests_properties(VesselKit.DGVGlow PROPERTIES TIMEOUT 30)

add_executable(Bases.Doc Bases.Doc.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/BaseDoc.cpp)
target_include_directories(Bases.Doc PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Bases.Doc Catch2::Catch2WithMain)
set_target_properties(Bases.Doc PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Bases.Doc COMMAND $<TARGET_FILE:Bases.Doc>)
set_tests_properties(Bases.Doc PROPERTIES TIMEOUT 30)
# [basebuilder] a base's text as objects to add, move and remove (Src/Orbiter/BaseText.h)
add_executable(Bases.Text Bases.Text.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/BaseText.cpp)
target_include_directories(Bases.Text PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_compile_definitions(Bases.Text PRIVATE BRIGHTON_CFG="${CMAKE_SOURCE_DIR}/Src/Celbody/Moon/Config/Moon/Base/Brighton.cfg")
target_link_libraries(Bases.Text Catch2::Catch2WithMain)
set_target_properties(Bases.Text PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Bases.Text COMMAND $<TARGET_FILE:Bases.Text>)
set_tests_properties(Bases.Text PROPERTIES TIMEOUT 30)

# the terrain and its texture about a pole (PolarElevation.h, PolarAlbedo.h)
add_executable(Terrain.Poles Terrain.Poles.cpp)
target_include_directories(Terrain.Poles PRIVATE ${CMAKE_SOURCE_DIR}/Orbitersdk/include ${CMAKE_SOURCE_DIR}/OVP/VulkanClient)
target_link_libraries(Terrain.Poles Catch2::Catch2WithMain)
set_target_properties(Terrain.Poles PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Terrain.Poles COMMAND $<TARGET_FILE:Terrain.Poles>)
set_tests_properties(Terrain.Poles PROPERTIES TIMEOUT 30)

# [basebuilder] the base-kit piece catalogue (Src/Orbiter/BaseKit.h)
add_executable(Bases.Kit Bases.Kit.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/BaseKit.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/BaseText.cpp)
target_include_directories(Bases.Kit PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_compile_definitions(Bases.Kit PRIVATE KIT_CFG="${CMAKE_SOURCE_DIR}/Config/BaseKit/Catalogue.cfg" SRC_ROOT="${CMAKE_SOURCE_DIR}")
target_link_libraries(Bases.Kit Catch2::Catch2WithMain)
set_target_properties(Bases.Kit PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Bases.Kit COMMAND $<TARGET_FILE:Bases.Kit>)
set_tests_properties(Bases.Kit PROPERTIES TIMEOUT 60)

# [basebuilder] M5: the builder's rules, undo stack and ground picking (Src/Orbiter/Builder.h)
# [basebuilder] M6: the launch model (orbit state, runway starts, pad fit, names)
add_executable(Launch.Model Launch.Model.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Launch.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Launch.Model PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Launch.Model Catch2::Catch2WithMain)
set_target_properties(Launch.Model PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Launch.Model COMMAND $<TARGET_FILE:Launch.Model>)
set_tests_properties(Launch.Model PROPERTIES TIMEOUT 60)

add_executable(Builder.Model Builder.Model.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Builder.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/BaseKit.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/BaseText.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Builder.Model PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_compile_definitions(Builder.Model PRIVATE KIT_CFG="${CMAKE_SOURCE_DIR}/Config/BaseKit/Catalogue.cfg" APHRODITE_CFG="${CMAKE_SOURCE_DIR}/Src/Celbody/Vsop87/Venus/Config/Venus/Base/Aphrodite.cfg")
target_link_libraries(Builder.Model Catch2::Catch2WithMain)
set_target_properties(Builder.Model PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Builder.Model COMMAND $<TARGET_FILE:Builder.Model>)
set_tests_properties(Builder.Model PROPERTIES TIMEOUT 60)

# [basebuilder] Worlds on disk (Src/Orbiter/WorldStore.h)
add_executable(Worlds.Store Worlds.Store.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/WorldStore.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/WorldStart.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/ShipList.cpp)
target_include_directories(Worlds.Store PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Worlds.Store Catch2::Catch2WithMain)
target_compile_definitions(Worlds.Store PRIVATE SHIPS_CFG="${CMAKE_SOURCE_DIR}/Config/Launchpad/Ships.cfg")
set_target_properties(Worlds.Store PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Worlds.Store COMMAND $<TARGET_FILE:Worlds.Store>)
set_tests_properties(Worlds.Store PROPERTIES TIMEOUT 30)

# [basebuilder] Creator ship design snapshots (Src/Orbiter/ShipDefs.h)
add_executable(Worlds.ShipDefs Worlds.ShipDefs.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/ShipDefs.cpp)
target_include_directories(Worlds.ShipDefs PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Worlds.ShipDefs Catch2::Catch2WithMain)
set_target_properties(Worlds.ShipDefs PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Worlds.ShipDefs COMMAND $<TARGET_FILE:Worlds.ShipDefs>)
set_tests_properties(Worlds.ShipDefs PROPERTIES TIMEOUT 30)

# The GPU particle pool's bookkeeping (CPU only, no Vulkan)
add_executable(Particles.Pool Particles.Pool.cpp
	${CMAKE_SOURCE_DIR}/OVP/VulkanClient/ParticlePool.cpp)
target_include_directories(Particles.Pool PRIVATE ${CMAKE_SOURCE_DIR}/OVP/VulkanClient)
target_link_libraries(Particles.Pool Catch2::Catch2WithMain)
set_target_properties(Particles.Pool PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Particles.Pool COMMAND $<TARGET_FILE:Particles.Pool>)
set_tests_properties(Particles.Pool PROPERTIES TIMEOUT 60)

# The automatic exposure (CPU only, no Vulkan)
add_executable(Vulkan.Exposure VulkanExposure.cpp)
target_include_directories(Vulkan.Exposure PRIVATE ${CMAKE_SOURCE_DIR}/OVP/VulkanClient)
target_link_libraries(Vulkan.Exposure Catch2::Catch2WithMain)
set_target_properties(Vulkan.Exposure PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Vulkan.Exposure COMMAND $<TARGET_FILE:Vulkan.Exposure>)
set_tests_properties(Vulkan.Exposure PROPERTIES TIMEOUT 60)

# Conics of transfer planning (Lambert, departure hyperbola, B-plane)
add_executable(Transfer.Conics Transfer.Conics.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Conics.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Maneuver.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Transfer.Conics PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Transfer.Conics Catch2::Catch2WithMain)
set_target_properties(Transfer.Conics PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Transfer.Conics COMMAND $<TARGET_FILE:Transfer.Conics>)
set_tests_properties(Transfer.Conics PROPERTIES TIMEOUT 60)

# The external camera's geometry (frames, pitch limit, trackball, flyby)
add_executable(Camera.Rig Camera.Rig.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/CamRig.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Camera.Rig PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Camera.Rig Catch2::Catch2WithMain)
set_target_properties(Camera.Rig PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Camera.Rig COMMAND $<TARGET_FILE:Camera.Rig>)
set_tests_properties(Camera.Rig PROPERTIES TIMEOUT 60)

# A vessel's tremble in the air
add_executable(Vessel.Rumble Vessel.Rumble.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Rumble.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Vessel.Rumble PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Vessel.Rumble Catch2::Catch2WithMain)
set_target_properties(Vessel.Rumble PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Vessel.Rumble COMMAND $<TARGET_FILE:Vessel.Rumble>)
set_tests_properties(Vessel.Rumble PROPERTIES TIMEOUT 60)

# The pilot's head on its spring (3D cockpit)
add_executable(Head.Spring Head.Spring.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/HeadSpring.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Rumble.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Head.Spring PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Head.Spring Catch2::Catch2WithMain)
set_target_properties(Head.Spring PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Head.Spring COMMAND $<TARGET_FILE:Head.Spring>)
set_tests_properties(Head.Spring PROPERTIES TIMEOUT 60)

# Gravity-assist routes (patched conics, optimiser; the Cassini1 benchmark)
add_executable(Transfer.Routes Transfer.Routes.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Routes.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Conics.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Maneuver.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Transfer.Routes PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Transfer.Routes Catch2::Catch2WithMain)
set_target_properties(Transfer.Routes PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Transfer.Routes COMMAND $<TARGET_FILE:Transfer.Routes>)
set_tests_properties(Transfer.Routes PROPERTIES TIMEOUT 300)

# Special relativity of relativistic flight (boosts, light, motion, trips)
add_executable(Relativity.Kinematics Relativity.Kinematics.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Relativity.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Relativity.Kinematics PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Relativity.Kinematics Catch2::Catch2WithMain)
set_target_properties(Relativity.Kinematics PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Relativity.Kinematics COMMAND $<TARGET_FILE:Relativity.Kinematics>)
set_tests_properties(Relativity.Kinematics PROPERTIES TIMEOUT 120)

# The way of a warp drive between the bodies: speed, course, drop-out point, arrival burn
add_executable(Warp.Path Warp.Path.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/WarpPath.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Warp.Path PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Warp.Path Catch2::Catch2WithMain)
set_target_properties(Warp.Path PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Warp.Path COMMAND $<TARGET_FILE:Warp.Path>)
set_tests_properties(Warp.Path PROPERTIES TIMEOUT 60)

# The light bent by a warp drive's field: rays, the table the sky is drawn from, the markers
add_executable(Warp.Lens Warp.Lens.cpp)
target_include_directories(Warp.Lens PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Warp.Lens Catch2::Catch2WithMain)
set_target_properties(Warp.Lens PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Warp.Lens COMMAND $<TARGET_FILE:Warp.Lens>)
set_tests_properties(Warp.Lens PROPERTIES TIMEOUT 60)

# Kinds of stars (the Relativistic Travel MFD's list of targets)
add_executable(Stars.Class Stars.Class.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/StarClass.cpp)
target_include_directories(Stars.Class PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Stars.Class Catch2::Catch2WithMain)
set_target_properties(Stars.Class PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Stars.Class COMMAND $<TARGET_FILE:Stars.Class>)
set_tests_properties(Stars.Class PROPERTIES TIMEOUT 60)

# The cities' maps load, their pavements are drawn whole (CityKerbs.h)
add_executable(Cities.Kerbs Cities.Kerbs.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/CityOsm.cpp)
target_include_directories(Cities.Kerbs PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/OVP/VulkanClient)
target_compile_definitions(Cities.Kerbs PRIVATE CITY_MAPS="${CMAKE_SOURCE_DIR}/Config/Cities/OpenStreetMap")
target_link_libraries(Cities.Kerbs Catch2::Catch2WithMain zlib)
set_target_properties(Cities.Kerbs PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Cities.Kerbs COMMAND $<TARGET_FILE:Cities.Kerbs>)
set_tests_properties(Cities.Kerbs PROPERTIES TIMEOUT 120)

# The sea's swell (shared by the physics and the client)
add_executable(Water.Swell Water.Swell.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/SeaSwell.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/SeaShelter.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Water.Swell PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Water.Swell Catch2::Catch2WithMain)
set_target_properties(Water.Swell PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Water.Swell COMMAND $<TARGET_FILE:Water.Swell>)
set_tests_properties(Water.Swell PROPERTIES TIMEOUT 60)

# What a body shows the water: the union of its hulls, its panels
add_executable(Water.Volume Water.Volume.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/HullWater.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Parallel.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/ConvexGeometry.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Water.Volume PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Water.Volume Catch2::Catch2WithMain)
set_target_properties(Water.Volume PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Water.Volume COMMAND $<TARGET_FILE:Water.Volume>)
set_tests_properties(Water.Volume PROPERTIES TIMEOUT 60)

# The temperatures of a hull's skin
add_executable(HeatPoints HeatPoints.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/HeatPoints.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(HeatPoints PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(HeatPoints Catch2::Catch2WithMain)
set_target_properties(HeatPoints PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME HeatPoints COMMAND $<TARGET_FILE:HeatPoints>)
set_tests_properties(HeatPoints PROPERTIES TIMEOUT 60)

# The water's forces and a body's motion in it
add_executable(Water.Hydro Water.Hydro.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Hydro.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/HullWater.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Parallel.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/ConvexGeometry.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Water.Hydro PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Water.Hydro Catch2::Catch2WithMain)
set_target_properties(Water.Hydro PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Water.Hydro COMMAND $<TARGET_FILE:Water.Hydro>)
set_tests_properties(Water.Hydro PROPERTIES TIMEOUT 120)

# Vessel definitions (Vessels/<Class>/vessel.def): parse, validate, write
add_executable(VesselDef.Format VesselDef.Format.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDef.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefExpr.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefLogic.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefFx.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefStack.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefCockpit.cpp)
target_include_directories(VesselDef.Format PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_compile_definitions(VesselDef.Format PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(VesselDef.Format Catch2::Catch2WithMain)
set_target_properties(VesselDef.Format PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME VesselDef.Format COMMAND $<TARGET_FILE:VesselDef.Format>)
set_tests_properties(VesselDef.Format PROPERTIES TIMEOUT 60)
# ... parts: transforms, mirror images, nodes and attachments, per-part keys, mass of rotated parts
add_executable(VesselDef.Parts VesselDef.Parts.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDef.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefExpr.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefLogic.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefFx.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefStack.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefCockpit.cpp)
target_include_directories(VesselDef.Parts PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_compile_definitions(VesselDef.Parts PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(VesselDef.Parts Catch2::Catch2WithMain)
set_target_properties(VesselDef.Parts PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME VesselDef.Parts COMMAND $<TARGET_FILE:VesselDef.Parts>)
set_tests_properties(VesselDef.Parts PROPERTIES TIMEOUT 60)
# ... the engine look and sound keys (VesselDefFx)
add_executable(VesselDef.Fx VesselDef.Fx.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDef.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefExpr.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefLogic.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefFx.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefStack.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefCockpit.cpp)
target_include_directories(VesselDef.Fx PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_link_libraries(VesselDef.Fx Catch2::Catch2WithMain)
set_target_properties(VesselDef.Fx PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME VesselDef.Fx COMMAND $<TARGET_FILE:VesselDef.Fx>)
set_tests_properties(VesselDef.Fx PROPERTIES TIMEOUT 60)
# [stacks] ... a staged ship's stack and sequence, the staging effects, the stack's channels (VesselDefStack)
add_executable(VesselDef.Stack VesselDef.Stack.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDef.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefExpr.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefLogic.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefFx.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefStack.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefCockpit.cpp)
target_include_directories(VesselDef.Stack PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_compile_definitions(VesselDef.Stack PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(VesselDef.Stack Catch2::Catch2WithMain)
set_target_properties(VesselDef.Stack PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME VesselDef.Stack COMMAND $<TARGET_FILE:VesselDef.Stack>)
set_tests_properties(VesselDef.Stack PROPERTIES TIMEOUT 60)

# [creator] Creator mode's model (Src/Orbiter/Creator/Model.h): auto RCS, figures, checks, the document
add_executable(Creator.Model Creator.Model.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/Model.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/PartsBalance.cpp # [shape-edit]
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/ShapeOps.cpp # [shapeops19] (Shape mode's pure edits)
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/RefImages.cpp # [refimg19] (the reference images' checks)
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/Tech.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/KitCatalogue.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/ShapeGen.cpp # [r19] (tech levels: the catalogue's families, the generator's builds)
	
	${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDef.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefExpr.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefLogic.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefFx.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefStack.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefCockpit.cpp)
target_include_directories(Creator.Model PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_compile_definitions(Creator.Model PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(Creator.Model Catch2::Catch2WithMain imgui) # ([refimg19] ImVec2)
set_target_properties(Creator.Model PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Creator.Model COMMAND $<TARGET_FILE:Creator.Model> WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
set_tests_properties(Creator.Model PROPERTIES TIMEOUT 60 ENVIRONMENT "MALLOC_PERTURB_=165") # [impl17] (a read of freed memory fails)
# [catalogue] the kit catalogue and kit model (Src/Orbiter/Creator/Kit.h, design 5 M2b) on the
# stock kit's pilot parts: the pilot ship assembled through the model equals Tests/Kit/KitPilot,
# size changes, removal, edited fields, Save's copy, a newer kit
add_executable(Creator.Kit Creator.Kit.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/KitCatalogue.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/KitModel.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/KitMove.cpp # [gizmo19] (KitMove)
	 ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/CockpitModel.cpp # [cockpit]
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/GuideModel.cpp # [guided]
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/KitShapes.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/ShapeGen.cpp # [shapes]
	${CMAKE_SOURCE_DIR}/Src/Orbiter/ConvexGeometry.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp # [r19] (task 5.2: kit::RootExtension)
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/Tech.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/Calc.cpp # [r19]
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/PartsAero.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/PartsBalance.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/Model.cpp # [shape-edit]
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/StageModel.cpp # [impl16] (the steps written from the decouplers, on kit ships)
	${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDef.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefExpr.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefLogic.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefFx.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefStack.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefCockpit.cpp)
target_include_directories(Creator.Kit PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_compile_definitions(Creator.Kit PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(Creator.Kit Catch2::Catch2WithMain)
set_target_properties(Creator.Kit PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Creator.Kit COMMAND $<TARGET_FILE:Creator.Kit> WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
set_tests_properties(Creator.Kit PROPERTIES TIMEOUT 60)
# [r19] the calibration ships (design 19, 9 and 12; task 5.3): CalibDG (Future) and CalibShuttle (Real) built through the
# kit model from the Airframe templates, within 10 % of the stock Delta-glider and Atlantis; written to Tests/Kit/Calib*
# (CREATOR_CALIB=write), flown by Scenario.CalibLift
add_executable(Creator.Calib Creator.Calib.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/KitCatalogue.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/KitModel.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/KitMove.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/CockpitModel.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/GuideModel.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/KitShapes.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/ShapeGen.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/ConvexGeometry.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/Tech.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/Calc.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/PartsAero.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/PartsBalance.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/Model.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/StageModel.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDef.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefExpr.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefLogic.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefFx.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefStack.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefCockpit.cpp)
target_include_directories(Creator.Calib PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_compile_definitions(Creator.Calib PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(Creator.Calib Catch2::Catch2WithMain)
set_target_properties(Creator.Calib PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Creator.Calib COMMAND $<TARGET_FILE:Creator.Calib> WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
set_tests_properties(Creator.Calib PROPERTIES TIMEOUT 60)
# [shapes] the shape generators (Src/Orbiter/ShapeGen.h, design 5 M4a): volume and area against
# closed forms, every hull convex, the same parameters the same bytes, a fitted end's ring the kit's
add_executable(Shapes.Gen Shapes.Gen.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/ShapeGen.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/ConvexGeometry.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Shapes.Gen PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_compile_definitions(Shapes.Gen PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(Shapes.Gen Catch2::Catch2WithMain)
set_target_properties(Shapes.Gen PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Shapes.Gen COMMAND $<TARGET_FILE:Shapes.Gen> WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
set_tests_properties(Shapes.Gen PROPERTIES TIMEOUT 120)
# ... and a command-line tool for them (gen, starters, part): Utils/ShapeGenTool
add_executable(ShapeGenTool ${CMAKE_SOURCE_DIR}/Utils/ShapeGenTool/ShapeGenTool.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/ShapeGen.cpp)
target_include_directories(ShapeGenTool PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
set_target_properties(ShapeGenTool PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
# [stages] the Stages workbench's model (Src/Orbiter/Creator/StageModel.h): pieces placed by the
# joints, stage groups, the staged burn against hand sums, the preview, the written sequence
add_executable(Creator.Stages Creator.Stages.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/StageModel.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDef.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefExpr.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefLogic.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefFx.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefStack.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefCockpit.cpp)
target_include_directories(Creator.Stages PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_compile_definitions(Creator.Stages PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}") # [impl13] (Tests/Kit/KitBoosters)
target_link_libraries(Creator.Stages Catch2::Catch2WithMain)
set_target_properties(Creator.Stages PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Creator.Stages COMMAND $<TARGET_FILE:Creator.Stages> WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
set_tests_properties(Creator.Stages PROPERTIES TIMEOUT 60)
# [flightlog] the flight log's pure parts: goals, the flights folder (Src/Orbiter/Creator/FlightGoals.h, FlightFolder.h)
add_executable(Creator.Flight Creator.Flight.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/FlightGoals.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/FlightFolder.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/FlightsModel.cpp) # [flights]
target_include_directories(Creator.Flight PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
target_link_libraries(Creator.Flight Catch2::Catch2WithMain zlib)
set_target_properties(Creator.Flight PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Creator.Flight COMMAND $<TARGET_FILE:Creator.Flight>)
set_tests_properties(Creator.Flight PROPERTIES TIMEOUT 60)
# [gizmo19] the hangar's move and rotate gizmo: its pure maths (Src/Orbiter/Creator/Gizmo.h, design 19, 6.3)
add_executable(Creator.Gizmo Creator.Gizmo.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Creator/Gizmo.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Creator.Gizmo PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Creator.Gizmo Catch2::Catch2WithMain imgui)
set_target_properties(Creator.Gizmo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Creator.Gizmo COMMAND $<TARGET_FILE:Creator.Gizmo>)
set_tests_properties(Creator.Gizmo PROPERTIES TIMEOUT 60)
# [panes19] Shape mode's flat panes: the orthographic projection's pure maths (Src/Orbiter/Creator/ShapePanes.h,
# design 19, 7.1)
add_executable(Creator.ShapePanes Creator.ShapePanes.cpp)
target_include_directories(Creator.ShapePanes PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json) # ([refimg19] ShapePanes.h: RefPlace)
target_link_libraries(Creator.ShapePanes Catch2::Catch2WithMain imgui)
set_target_properties(Creator.ShapePanes PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Creator.ShapePanes COMMAND $<TARGET_FILE:Creator.ShapePanes>)
set_tests_properties(Creator.ShapePanes PROPERTIES TIMEOUT 60)

# ... and a command-line tool for them (check, fmt, mass, hash)
add_executable(VesselDefTool ${CMAKE_SOURCE_DIR}/Utils/VesselDefTool/VesselDefTool.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDef.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefExpr.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefLogic.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefFx.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefStack.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/VesselDefCockpit.cpp)
target_include_directories(VesselDefTool PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
set_target_properties(VesselDefTool PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")

# Data airfoil models: tables (to the bit as the equivalent callback),
# monotone cubic interpolation, the flat plate, sampling the stock wings
add_executable(Aero.Airfoils Aero.Airfoils.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/AirfoilModel.cpp)
target_include_directories(Aero.Airfoils PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${ORBITER_SOURCE_SDK_INCLUDE_DIR}
	$<TARGET_PROPERTY:lua::lib,INTERFACE_INCLUDE_DIRECTORIES>)
target_link_libraries(Aero.Airfoils Catch2::Catch2WithMain)
set_target_properties(Aero.Airfoils PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Aero.Airfoils COMMAND $<TARGET_FILE:Aero.Airfoils>)
set_tests_properties(Aero.Airfoils PROPERTIES TIMEOUT 60)

# Aerodynamics from shape: the vortex lattice against known wings,
# silhouettes and wetted area of boxes, the stable margin
add_executable(Aero.Shape Aero.Shape.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/AutoAero.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Vecmat.cpp)
target_include_directories(Aero.Shape PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${ORBITER_SOURCE_SDK_INCLUDE_DIR}
	$<TARGET_PROPERTY:lua::lib,INTERFACE_INCLUDE_DIRECTORIES>)
target_link_libraries(Aero.Shape Catch2::Catch2WithMain)
target_compile_definitions(Aero.Shape PRIVATE SOURCE_DIR="${CMAKE_SOURCE_DIR}") # [shape-edit] (the golden reads a stock mesh)
set_target_properties(Aero.Shape PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Aero.Shape COMMAND $<TARGET_FILE:Aero.Shape>)
set_tests_properties(Aero.Shape PROPERTIES TIMEOUT 60)

# Rotating black holes: Kerr spacetime, geodesics, observers
add_executable(Kerr.Geodesics Kerr.Geodesics.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Kerr.cpp
)
target_include_directories(Kerr.Geodesics PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Kerr.Geodesics Catch2::Catch2WithMain)
set_target_properties(Kerr.Geodesics PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Kerr.Geodesics COMMAND $<TARGET_FILE:Kerr.Geodesics>)
set_tests_properties(Kerr.Geodesics PROPERTIES TIMEOUT 120)

# The audio engine, offline (no device): buses, volumes, fades, WAV files
find_package(Threads REQUIRED)
add_executable(Audio.Engine Audio.Engine.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/AudioEngine.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Ears.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/WavWriter.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Miniaudio.cpp)
target_include_directories(Audio.Engine PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/miniaudio)
target_link_libraries(Audio.Engine Catch2::Catch2WithMain ${CMAKE_DL_LIBS} Threads::Threads m)
set_target_properties(Audio.Engine PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Audio.Engine COMMAND $<TARGET_FILE:Audio.Engine>)
set_tests_properties(Audio.Engine PROPERTIES TIMEOUT 60)

# How sound travels: the air, travel time, Doppler, the shock cone
add_executable(Audio.Propagation Audio.Propagation.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Medium.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Track.cpp)
target_include_directories(Audio.Propagation PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Audio.Propagation Catch2::Catch2WithMain)
set_target_properties(Audio.Propagation PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Audio.Propagation COMMAND $<TARGET_FILE:Audio.Propagation>)
set_tests_properties(Audio.Propagation PROPERTIES TIMEOUT 60)

# The world without Orbiter (a scene of its own): fly-bys, the shock cone, the
# cockpit, vacuum; emitters' handles, bodies' identities
add_executable(Audio.World Audio.World.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/World.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Synth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/ClipSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Track.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Medium.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/PathNode.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Hrtf.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/AudioEngine.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Ears.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Assets.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/DebugEnv.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Loudness.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Miniaudio.cpp)
target_include_directories(Audio.World PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/miniaudio)
target_link_libraries(Audio.World Catch2::Catch2WithMain ${CMAKE_DL_LIBS} Threads::Threads m)
set_target_properties(Audio.World PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Audio.World COMMAND $<TARGET_FILE:Audio.World>)
set_tests_properties(Audio.World PROPERTIES TIMEOUT 60)

# The contacts' shared parts (no Orbiter): one-shots released when their sound
# arrives, the structure's emitter, recordings in takes and tiers
# (SampleBank), ContactVoices - its voices, its body, its time per block
add_executable(Audio.ContactVoices Audio.ContactVoices.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/World.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Synth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/ClipSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/ContactVoices.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/SampleBank.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Track.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Medium.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/PathNode.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Hrtf.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/AudioEngine.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Ears.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Assets.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/DebugEnv.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Loudness.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Miniaudio.cpp)
target_include_directories(Audio.ContactVoices PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/miniaudio)
target_link_libraries(Audio.ContactVoices Catch2::Catch2WithMain ${CMAKE_DL_LIBS} Threads::Threads m)
set_target_properties(Audio.ContactVoices PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Audio.ContactVoices COMMAND $<TARGET_FILE:Audio.ContactVoices>)
set_tests_properties(Audio.ContactVoices PROPERTIES TIMEOUT 60)

# The flight as the sound follows it (FlightState): recorded traces and tables; the crew's lines' table
add_executable(Audio.Flight Audio.Flight.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/FlightState.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/CrewLines.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/DebugEnv.cpp)
target_include_directories(Audio.Flight PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_compile_definitions(Audio.Flight PRIVATE TESTS_DIR="${CMAKE_SOURCE_DIR}/Tests" SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(Audio.Flight Catch2::Catch2WithMain)
set_target_properties(Audio.Flight PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Audio.Flight COMMAND $<TARGET_FILE:Audio.Flight>)
set_tests_properties(Audio.Flight PROPERTIES TIMEOUT 60)

# What the contacts do (ContactModel): touchdowns, strikes, levels, docking; the log's lines
add_executable(Audio.Contacts Audio.Contacts.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Contacts.cpp ${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Track.cpp)
target_include_directories(Audio.Contacts PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter)
target_link_libraries(Audio.Contacts Catch2::Catch2WithMain)
set_target_properties(Audio.Contacts PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Audio.Contacts COMMAND $<TARGET_FILE:Audio.Contacts>)
set_tests_properties(Audio.Contacts PROPERTIES TIMEOUT 60)

# The synthesizers: levels, spectra, booms, rocket noise
set(AUDIO_SYNTH_SOURCES
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/AudioEngine.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Ears.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/PathNode.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Hrtf.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Loudness.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Assets.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/DebugEnv.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Synth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/ClipSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/RocketSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/RcsSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/WindSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/BoomSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/BlastSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/FireSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/SplashSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/ThunderSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/CreakSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/ContactVoices.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/AmbienceSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/MusicSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/RadioSynth.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/WavWriter.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Audio/Miniaudio.cpp)
add_executable(Audio.Synth Audio.Synth.cpp ${AUDIO_SYNTH_SOURCES})
target_compile_definitions(Audio.Synth PRIVATE AUDIO_SYNTH_TEST)
target_include_directories(Audio.Synth PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/miniaudio)
target_link_libraries(Audio.Synth Catch2::Catch2WithMain ${CMAKE_DL_LIBS} Threads::Threads m)
set_target_properties(Audio.Synth PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Audio.Synth COMMAND $<TARGET_FILE:Audio.Synth> WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}) # (Sound/Contacts: the contacts' recordings)
set_tests_properties(Audio.Synth PROPERTIES TIMEOUT 120)

# The audio thread's rules: rendering allocates nothing; sources created and
# destroyed while a real audio thread (the null backend's) renders them
add_executable(Audio.Churn Audio.Churn.cpp ${AUDIO_SYNTH_SOURCES})
target_include_directories(Audio.Churn PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/miniaudio)
target_link_libraries(Audio.Churn Catch2::Catch2WithMain ${CMAKE_DL_LIBS} Threads::Threads m)
set_target_properties(Audio.Churn PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
add_test(NAME Audio.Churn COMMAND $<TARGET_FILE:Audio.Churn> WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
set_tests_properties(Audio.Churn PROPERTIES TIMEOUT 120)
# ... with ThreadSanitizer: the races between the threads
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
	add_executable(Audio.ChurnTSan Audio.Churn.cpp ${AUDIO_SYNTH_SOURCES})
	target_compile_definitions(Audio.ChurnTSan PRIVATE AUDIO_TSAN)
	target_compile_options(Audio.ChurnTSan PRIVATE -fsanitize=thread -g -O1)
	target_link_options(Audio.ChurnTSan PRIVATE -fsanitize=thread)
	target_include_directories(Audio.ChurnTSan PRIVATE ${CMAKE_SOURCE_DIR}/Src/Orbiter ${CMAKE_SOURCE_DIR}/Extern/miniaudio)
	target_link_libraries(Audio.ChurnTSan Catch2::Catch2WithMain ${CMAKE_DL_LIBS} Threads::Threads m)
	set_target_properties(Audio.ChurnTSan PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${ORBITER_BINARY_ROOT_DIR}")
	add_test(NAME Audio.ChurnTSan COMMAND $<TARGET_FILE:Audio.ChurnTSan> "Sources come and go*" WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
	set_tests_properties(Audio.ChurnTSan PROPERTIES TIMEOUT 300 ENVIRONMENT "TSAN_OPTIONS=halt_on_error=1 second_deadlock_stack=1")
endif()

# Scenario tests need an Orbiter executable that runs without graphics client
if (ORBITER_HEADLESS)
	set(ORBITER_TEST_EXE $<TARGET_FILE:${OrbiterTgt}>)
elseif (BUILD_ORBITER_SERVER)
	set(ORBITER_TEST_EXE $<TARGET_FILE:Orbiter_server>)
endif()

if (ORBITER_TEST_EXE)

	# Sanity check for scenario tests
	add_test(
		NAME "Scenario.SanityCheck"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/Delta-glider/Smack!.scn" "--maxframes=60"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.SanityCheck PROPERTIES TIMEOUT 60)

	# Register scenario tests (with a fixed time step: repeatable, and not
	# bound to real time)
	file(GLOB TestScenarios "${CMAKE_SOURCE_DIR}/Scenarios/Tests/*.scn")
	foreach(Scenario ${TestScenarios})
		get_filename_component(test_name ${Scenario} NAME_WE)
		add_test(
			NAME "Scenario.${test_name}"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${Scenario}" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Scenario.${test_name} PROPERTIES TIMEOUT 60)
	endforeach()
	# (the slope test needs the slope of the elevation data, without procedural
	# detail, and no boulders in the way)
	set_tests_properties(Scenario.ContactSlopeTest PROPERTIES ENVIRONMENT "ORBITER_NO_TERRAIN_DETAIL=1;ORBITER_NO_SCATTER=1")
	# (the hovering ship drifts off the runway and sets down among the Cape's trees)
	set_tests_properties(Scenario.DGVHoverTest PROPERTIES ENVIRONMENT "ORBITER_NO_SCATTER=1")
	# (every pad of every base: and the bases' collision hulls are made anew
	# where their files changed, which is minutes on the first run)
	set_tests_properties(Scenario.BasePadsTest PROPERTIES TIMEOUT 600)
	# [basebuilder] a base keeps its text; the planet removes a base (and its VOR)
	set_tests_properties(Scenario.BaseTextTest PROPERTIES ENVIRONMENT "ORBITER_TEST_REMOVE_BASE=Moon/Brighton Beach")
	# (a city's map is given up a few seconds after it was left, not 45)
	set_tests_properties(Scenario.CityMapTest PROPERTIES ENVIRONMENT "ORBITER_CITYMAP_KEEP=3" TIMEOUT 180)
	set_tests_properties(Scenario.CityBaseTest PROPERTIES TIMEOUT 120)
	set_tests_properties(Scenario.CityWaterTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=1")
	# (every bridge of seven cities)
	set_tests_properties(Scenario.CityDecksTest PROPERTIES TIMEOUT 600)
	# transfer planning: searches and targeting, flights to the Moon and to Mars
	set_tests_properties(Scenario.TransferPlanTest Scenario.TransferFlightTest PROPERTIES TIMEOUT 180)
	set_tests_properties(Scenario.TransferMarsFlightTest PROPERTIES TIMEOUT 400)
	# gravity assists: route search, full-gravity targeting, suggestions
	set_tests_properties(Scenario.RoutePlanTest PROPERTIES TIMEOUT 180)
	set_tests_properties(Scenario.RouteFlightTest PROPERTIES TIMEOUT 1000)
	# relativistic flight: the ideal drive, clocks, impacts at speed, prediction
	set_tests_properties(Scenario.RelFlightTest PROPERTIES TIMEOUT 120)
	set_tests_properties(Scenario.RelTripTest PROPERTIES TIMEOUT 400)
	# ... at rest by planets and moons, big and small: held there, under time warp, disengaged
	set_tests_properties(Scenario.RelHoldTest PROPERTIES TIMEOUT 200)
	# ... one ship to Proxima b and home, saved and loaded on the way
	set_tests_properties(Scenario.RelRoundTripTest PROPERTIES TIMEOUT 200 FIXTURES_SETUP RelRoundTrip)
	add_test(
		NAME Scenario.RelRoundTripBackTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/RelRoundTrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.RelRoundTripBackTest PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED RelRoundTrip)
	# interstellar flight: deep space, ship-time warp, a trip to a star
	set_tests_properties(Scenario.InterstellarTest PROPERTIES TIMEOUT 400)
	# black holes: orbit, hover and fall in a Kerr spacetime
	set_tests_properties(Scenario.BlackHoleTest PROPERTIES TIMEOUT 300)
	# neutron stars: the pulsars of Config/Systems, an orbit, tides
	set_tests_properties(Scenario.NeutronStarTest PROPERTIES TIMEOUT 200 ENVIRONMENT "ORBITER_DAMAGE=1")
	# DeltaGlider V: the Systems failures option, off (warnings only) and on (a second run of the same scenario)
	set_tests_properties(Scenario.DGVFailuresTest PROPERTIES ENVIRONMENT "ORBITER_SYSTEMS_FAILURES=0")
	add_test(
		NAME Scenario.DGVFailuresOnTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/Tests/DGVFailuresTest.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVFailuresOnTest PROPERTIES TIMEOUT 60 ENVIRONMENT "ORBITER_SYSTEMS_FAILURES=1")
	# ... its systems saved and loaded (the save test writes the scenario and the values the load test checks)
	set_tests_properties(Scenario.DGVSaveTest PROPERTIES FIXTURES_SETUP DGVRoundtrip)
	add_test(
		NAME Scenario.DGVLoadTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/DGVRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED DGVRoundtrip)
	# ... its payloads, loaded and saved
	set_tests_properties(Scenario.DGVPayloadTest PROPERTIES FIXTURES_SETUP DGVPayloads)
	add_test(
		NAME Scenario.DGVPayloadLoadTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/DGVPayloadRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVPayloadLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED DGVPayloads)
	# ... recorded and played back
	set_tests_properties(Scenario.DGVRecordTest PROPERTIES FIXTURES_SETUP DGVRecording)
	add_test(
		NAME Scenario.DGVPlaybackTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Playback/DGVRecord.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVPlaybackTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED DGVRecording)
	set_tests_properties(Scenario.DGVLoadRecordTest PROPERTIES FIXTURES_SETUP DGVLoadRecording)
	add_test(
		NAME Scenario.DGVLoadPlaybackTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Playback/DGVLoad.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVLoadPlaybackTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED DGVLoadRecording)
	# ... crates set down beside it and taken up again: saved, and played back
	set_tests_properties(Scenario.DGVSetDownTest PROPERTIES FIXTURES_SETUP DGVSetDown)
	add_test(
		NAME Scenario.DGVSetDownLoadTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/DGVSetDownRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVSetDownLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED DGVSetDown)
	add_test(
		NAME Scenario.DGVSetDownPlaybackTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Playback/DGVSetDown.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVSetDownPlaybackTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED DGVSetDown)
	# ... its warp drive: the ring, saved on its way, and played back
	set_tests_properties(Scenario.DGVRingTest PROPERTIES TIMEOUT 180 FIXTURES_SETUP DGVRing)
	add_test(
		NAME Scenario.DGVRingLoadTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/DGVRingRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVRingLoadTest PROPERTIES TIMEOUT 120 FIXTURES_REQUIRED DGVRing)
	# ... and hit by others: it stops them, or is torn loose
	set_tests_properties(Scenario.DGVRingHitTest PROPERTIES TIMEOUT 60 ENVIRONMENT "ORBITER_DAMAGE=1")
	set_tests_properties(Scenario.DGVRingRecordTest PROPERTIES FIXTURES_SETUP DGVRingRecording)
	add_test(
		NAME Scenario.DGVRingPlaybackTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Playback/DGVRing.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVRingPlaybackTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED DGVRingRecording)
	# ... and its trips: to the Moon and to Mars, saved under way
	set_tests_properties(Scenario.DGVWarpTripTest PROPERTIES TIMEOUT 300 FIXTURES_SETUP DGVWarpTrip)
	add_test(
		NAME Scenario.DGVWarpTripLoadTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/DGVWarpTripRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVWarpTripLoadTest PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED DGVWarpTrip)
	add_test(
		NAME Scenario.DGVWarpTurnLoadTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/DGVWarpTurnRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVWarpTurnLoadTest PROPERTIES TIMEOUT 120 FIXTURES_REQUIRED DGVWarpTrip)
	set_tests_properties(Scenario.DGVWarpArrivalTest PROPERTIES TIMEOUT 300)
	set_tests_properties(Scenario.DGVWarpTripRecordTest PROPERTIES TIMEOUT 120 FIXTURES_SETUP DGVWarpTripRecording)
	add_test(
		NAME Scenario.DGVWarpTripPlaybackTest
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Playback/DGVWarpTrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DGVWarpTripPlaybackTest PROPERTIES TIMEOUT 120 FIXTURES_REQUIRED DGVWarpTripRecording)
	set_tests_properties(Scenario.DGVWarpTest PROPERTIES TIMEOUT 300)
	set_tests_properties(Scenario.BlackHoleTidesTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=1")
	# the Solar System's neighbours: stars of the catalogue, a binary's orbit, the origin in another system
	set_tests_properties(Scenario.SystemsTest PROPERTIES TIMEOUT 200)
	# exoplanets: their orbits, a transit, tidal locking, the procedural ground
	set_tests_properties(Scenario.ExoplanetTest PROPERTIES TIMEOUT 200)
	# saving and loading damage: the save test writes the scenario the load
	# test runs (in the build tree)
	set_tests_properties(Scenario.DamageSaveTest PROPERTIES FIXTURES_SETUP DamageRoundtrip ENVIRONMENT "ORBITER_DAMAGE=1")
	# old wreckage taken away when there is a lot of it, far and out of view: five
	# crashes, some minutes of flight; the wreckage saved is there again
	set_tests_properties(Scenario.WreckageTest PROPERTIES TIMEOUT 300 FIXTURES_SETUP WreckageRoundtrip
		ENVIRONMENT "ORBITER_DAMAGE=1;ORBITER_REPLAY_FRAMES=500;ORBITER_NO_SCATTER=1")
	add_test(
		NAME "Scenario.WreckageLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/WreckageRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.WreckageLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED WreckageRoundtrip ENVIRONMENT "ORBITER_DAMAGE=1;ORBITER_NO_SCATTER=1")
	# ([basebuilder] M6: the last ship destroyed in a crash)
	set_tests_properties(Scenario.LaunchLastShipTest PROPERTIES ENVIRONMENT "ORBITER_DAMAGE=1")
	add_test(
		NAME "Scenario.DamageLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/DamageRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.DamageLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED DamageRoundtrip)
	# [basebuilder] saving and loading a scenario's bases: the save test writes
	# the scenario the load test runs (in the build tree)
	set_tests_properties(Scenario.WorldBasesSaveTest PROPERTIES FIXTURES_SETUP WorldBasesRoundtrip)
	add_test(
		NAME "Scenario.WorldBasesLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/WorldBasesRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.WorldBasesLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED WorldBasesRoundtrip)
	# [basebuilder] live base edits carried by saves: the save test writes the scenario the load test runs
	# [basebuilder] M7: a floating base carried by saves: FloatingSaveTest writes FloatingRoundtrip.scn, FloatingLoadTest loads it
	set_tests_properties(Scenario.FloatingSaveTest PROPERTIES FIXTURES_SETUP FloatingRoundtrip)
	add_test(
		NAME "Scenario.FloatingLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/FloatingRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.FloatingLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED FloatingRoundtrip)
	# [basebuilder] M6: a launched ship carried by saves: LaunchSaveTest writes LaunchRoundtrip.scn, LaunchLoadTest loads it
	set_tests_properties(Scenario.LaunchSaveTest PROPERTIES FIXTURES_SETUP LaunchRoundtrip)
	add_test(
		NAME "Scenario.LaunchLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/LaunchRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.LaunchLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED LaunchRoundtrip)
	set_tests_properties(Scenario.BaseEditSaveTest PROPERTIES FIXTURES_SETUP BaseEditRoundtrip)
	add_test(
		NAME "Scenario.BaseEditLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/BaseEditRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.BaseEditLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED BaseEditRoundtrip)
	# [basebuilder] cleared ground carried by saves: BaseClearSaveTest writes BaseClearRoundtrip.scn, BaseClearLoadTest loads it
	set_tests_properties(Scenario.BaseClearSaveTest PROPERTIES FIXTURES_SETUP BaseClearRoundtrip)
	add_test(
		NAME "Scenario.BaseClearLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/BaseClearRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.BaseClearLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED BaseClearRoundtrip)
	# [basebuilder] worlds (Src/Orbiter/WorldSession.h): template worlds (Tests/Worlds/Templates)
	# copied to TestWorlds/ (ORBITER_WORLDS_DIR) before the tests that load their saves; a Creator
	# ship class of their own (WorldShip) in TestVessels/
	configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Worlds/Vessels/WorldShip/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/WorldShip/vessel.def COPYONLY)
	add_test(NAME Scenario.WorldFixtureClean COMMAND ${CMAKE_COMMAND} -E rm -rf ${ORBITER_BINARY_ROOT_DIR}/TestWorlds)
	add_test(NAME Scenario.WorldFixtureCopy COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/Worlds/Templates ${ORBITER_BINARY_ROOT_DIR}/TestWorlds)
	set_tests_properties(Scenario.WorldFixtureClean PROPERTIES FIXTURES_SETUP WorldClean)
	set_tests_properties(Scenario.WorldFixtureCopy PROPERTIES FIXTURES_SETUP WorldFixture FIXTURES_REQUIRED WorldClean)
	add_test(NAME Scenario.WorldFixtureStack COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR}/Stacks/StackRocket
		-DDST=${ORBITER_BINARY_ROOT_DIR}/TestWorlds/WStack/ShipDefs/StackRocket@00000000000000aa -P ${CMAKE_CURRENT_SOURCE_DIR}/Worlds/StackSnapshot.cmake)
	set_tests_properties(Scenario.WorldFixtureStack PROPERTIES FIXTURES_SETUP WorldFixture FIXTURES_REQUIRED WorldClean)
	foreach(w WTest:WorldSessionTest WSnap:WorldSnapshotTest WMiss:WorldMissingDefTest WNone:WorldNoShipLeft WExit:WorldExitTest WRoot:WorldRestartTest WStack:WorldStackTest WLaunch:LaunchLastShipWorldTest)
		string(REPLACE ":" ";" wp ${w})
		list(GET wp 0 world)
		list(GET wp 1 tname)
		set(save start)
		if(NOT world STREQUAL "WTest" AND NOT world STREQUAL "WExit" AND NOT world STREQUAL "WStack" AND NOT world STREQUAL "WLaunch")
			set(save quick-0001)
		endif()
		if(world STREQUAL "WRoot")
			set(save autosave-0001)
		endif()
		set(extra "--fixedstep=0.02")
		if(world STREQUAL "WExit")
			set(extra "--fixedstep=0.02" "--maxframes=60")
		endif()
		add_test(NAME Scenario.${tname}
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/TestWorlds/${world}/Saves/${save}.scn" ${extra}
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
		set_tests_properties(Scenario.${tname} PROPERTIES TIMEOUT 90 FIXTURES_REQUIRED WorldFixture
			ENVIRONMENT "ORBITER_WORLDS_DIR=TestWorlds;ORBITER_WORLD_AUTOSAVE_MIN=0.01")
	endforeach()
	set_tests_properties(Scenario.WorldNoShipLeft PROPERTIES PASS_REGULAR_EXPRESSION "World: no ship left")
	# ([basebuilder] M6: the last ship lost in a world, destroyed in a crash)
	set_tests_properties(Scenario.LaunchLastShipWorldTest PROPERTIES ENVIRONMENT "ORBITER_WORLDS_DIR=TestWorlds;ORBITER_WORLD_AUTOSAVE_MIN=0.01;ORBITER_DAMAGE=1")
	# a world's save that is gone (rotated away, deleted): no session, back to the launcher with why
	add_test(NAME Scenario.WorldSaveGone
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/TestWorlds/WRoot/Saves/autosave-0099.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
	set_tests_properties(Scenario.WorldSaveGone PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED WorldFixture
		ENVIRONMENT "ORBITER_WORLDS_DIR=TestWorlds" PASS_REGULAR_EXPRESSION "World: this save is gone: autosave-0099")
	set_tests_properties(Scenario.WorldExitTest PROPERTIES FIXTURES_SETUP WorldExit ENVIRONMENT "ORBITER_WORLDS_DIR=TestWorlds;ORBITER_WORLD_AUTOSAVE_MIN=0")
	add_test(NAME Scenario.WorldExitCheck COMMAND ${CMAKE_COMMAND} -DWORLD=${ORBITER_BINARY_ROOT_DIR}/TestWorlds/WExit -P ${CMAKE_CURRENT_SOURCE_DIR}/Worlds/ExitCheck.cmake)
	set_tests_properties(Scenario.WorldExitCheck PROPERTIES FIXTURES_REQUIRED WorldExit)
	# real water: a calm sea (no swell) for the floating test
	set_tests_properties(Scenario.WaterFloatTest PROPERTIES ENVIRONMENT "ORBITER_SEA_WIND=0;ORBITER_DAMAGE=0")
	set_tests_properties(Scenario.WaterEntryTest PROPERTIES ENVIRONMENT "ORBITER_DAMAGE=0")
	# vessel definitions: in the air and on the water (a calm sea)
	set_tests_properties(Scenario.VesselDefFlightTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_SEA_WIND=0")
	# ... their state saved by id: the save test writes the scenario the load test runs (in the build tree)
	set_tests_properties(Scenario.VesselDefSaveTest PROPERTIES FIXTURES_SETUP VdefRoundtrip ENVIRONMENT "ORBITER_DAMAGE=0")
	add_test(
		NAME "Scenario.VesselDefLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/VdefRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.VesselDefLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED VdefRoundtrip)
	# ... their behaviour (stage 2): keys, animations, bindings, docking; saved
	# mid-animation and loaded; recorded and played back; landing on the gear or the belly
	set_tests_properties(Scenario.VesselDefBehaviourTest PROPERTIES TIMEOUT 120 FIXTURES_SETUP VdefBehaviourRoundtrip ENVIRONMENT "ORBITER_DAMAGE=0")
	add_test(
		NAME "Scenario.VesselDefBehaviourLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/VdefBehaviourRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.VesselDefBehaviourLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED VdefBehaviourRoundtrip ENVIRONMENT "ORBITER_DAMAGE=0")
	set_tests_properties(Scenario.VesselDefRecordTest PROPERTIES TIMEOUT 60 FIXTURES_SETUP VdefRecording ENVIRONMENT "ORBITER_DAMAGE=0")
	add_test(
		NAME "Scenario.VesselDefPlaybackTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Playback/VdefRecord.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.VesselDefPlaybackTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED VdefRecording ENVIRONMENT "ORBITER_DAMAGE=0")
	set_tests_properties(Scenario.VesselDefLandingTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1")
	# vessel definitions built from parts (stage 5): the test vessel
	# (Tests/Parts/PartsTest, copied to the build tree's TestVessels/): its
	# structure, a collision, a break-up at its joints (damage on) saved and
	# loaded (PART_LOST), afloat on a calm sea
	configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Parts/PartsTest/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/PartsTest/vessel.def COPYONLY)
	set_tests_properties(Scenario.PartsTest PROPERTIES TIMEOUT 120 FIXTURES_SETUP PartsRoundtrip ENVIRONMENT "ORBITER_DAMAGE=1")
	add_test(
		NAME "Scenario.PartsLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/PartsRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.PartsLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED PartsRoundtrip ENVIRONMENT "ORBITER_DAMAGE=1")
	set_tests_properties(Scenario.PartsWaterTest PROPERTIES TIMEOUT 150 ENVIRONMENT "ORBITER_SEA_WIND=0;ORBITER_DAMAGE=0")
	# [kit] the stock parts kit's pilot ship (design 5, M1): a definition of the
	# five pilot parts (Tests/Kit/KitPilot, written by Utils/PartKit/pilotdef.py
	# from Parts/Stock/*.part; copied to the build tree's TestVessels/). It loads
	# with the part files' hulls, stands on its legs, test-fires, deploys its legs
	configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Kit/KitPilot/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/KitPilot/vessel.def COPYONLY)
	set_tests_properties(Scenario.KitPilotTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1")
	# [catalogue] the pilot ship (the definition the creator's kit model assembles: Creator.Kit) with
	# no tank line starts full, lifts off by its pilot's keys alone, climbs past 1000 m, stages nothing
	set_tests_properties(Scenario.KitFlightTest PROPERTIES TIMEOUT 180 ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1")
	# [m2a] the kit's first ships written by hand (design 5, M2a; Tests/Kit/<ship>/hand.def: parts by kit
	# type and size, made into vessel.def by Save's copy of the kit's values, Creator.Kit "[m2a]"): a
	# rocket flies its sequence (lift-off from the stand, staging, the parachute), a lander lands on its
	# legs on the Moon, a spaceplane rolls on its wheels, lifts off and lands (its shapes baked first).
	# KitSixty (60 parts) and the empty baseline are drawn by Tests/Bench (suite kit60)
	foreach(f KitRocket/vessel.def KitRocket/S1/vessel.def KitRocket/S2/vessel.def KitLander/vessel.def KitPlane/vessel.def KitSixty/vessel.def KitSixtyNone/vessel.def KitBoosters/vessel.def KitStand/vessel.def KitStandRel/vessel.def KitKestrel/vessel.def KitHall/vessel.def KitHallFuture/vessel.def)
		configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Kit/${f} ${ORBITER_BINARY_ROOT_DIR}/TestVessels/${f} COPYONLY)
	endforeach()
	set_tests_properties(Scenario.KitRocketTest PROPERTIES TIMEOUT 300 ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1")
	set_tests_properties(Scenario.KitLanderTest PROPERTIES TIMEOUT 240 ENVIRONMENT "ORBITER_DAMAGE=1;ORBITER_NO_SCATTER=1")
	# [impl13] the acceptance playtest's rocket (four radial boosters, one ship): drag after each jettison, the throttle keys relight the core
	set_tests_properties(Scenario.KitBoostersTest PROPERTIES TIMEOUT 180 ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1") # (damage off: set going at 700 m/s in a step, the pod's joint to the tank would break)
	set_tests_properties(Scenario.KitImpactTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=1;ORBITER_NO_SCATTER=1") # (its pod alone destroyed by a 300 m/s ground impact)
	set_tests_properties(Scenario.KitHoldTest PROPERTIES TIMEOUT 240 ENVIRONMENT "ORBITER_DAMAGE=1;ORBITER_NO_SCATTER=1") # (the prograde hold turns the long ship without swinging)
	set_tests_properties(Scenario.AtmWarpDebrisTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1") # (debris far behind do not limit the time acceleration)
	set_tests_properties(Scenario.KitFuelTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1") # (one store per tank: feeds, dropped tanks take their propellant)
	set_tests_properties(Scenario.KitChuteTest PROPERTIES TIMEOUT 180 ENVIRONMENT "ORBITER_DAMAGE=1;ORBITER_NO_SCATTER=1") # [impl16] (the chute opens reefed: the RCS blocks stay, the autopilot goes off)
	set_tests_properties(Scenario.KitHallTest PROPERTIES TIMEOUT 180 ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1") # [thruster] (the Hall thruster: delta-v and krypton in orbit, 1 atm, empty bottle)
	set_tests_properties(Scenario.KitStandTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1") # [impl16] (the stand holds until released: Space, or the release step)
	set_tests_properties(Scenario.KitKestrelTest PROPERTIES TIMEOUT 300 ENVIRONMENT "ORBITER_DAMAGE=1;ORBITER_NO_SCATTER=1") # [impl18] (the upper engine waits for its step; warp held to 10x coming down; the chute let go on touchdown, landed)
	add_test(NAME Kit.BakePlane COMMAND $<TARGET_FILE:ShapeGenTool> bake ${ORBITER_BINARY_ROOT_DIR}/TestVessels/KitPlane/vessel.def)
	set_tests_properties(Kit.BakePlane PROPERTIES FIXTURES_SETUP KitPlane)
	set_tests_properties(Scenario.KitPlaneTest PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED KitPlane ENVIRONMENT "ORBITER_NO_SCATTER=1")
	set_tests_properties(Scenario.KitPlaneCapeTest PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED KitPlane ENVIRONMENT "ORBITER_NO_SCATTER=1") # (the same on the Cape's SLF)
	# [shape-edit] real balance (design 5, 3.4): two ships of shapes and kit parts (Tests/Shapes, made
	# through the kit model) on "From the parts" aerodynamics: the margin measured in flight is the
	# balance check's; unflown, the aft-wing one glides, the forward-wing one tumbles. Their shapes'
	# meshes are baked by ShapeGenTool first (a fixture)
	foreach(c GlideAft GlideFwd)
		configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Shapes/${c}/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/${c}/vessel.def COPYONLY)
	endforeach()
	add_test(NAME Shapes.BakeGlide COMMAND $<TARGET_FILE:ShapeGenTool> bake ${ORBITER_BINARY_ROOT_DIR}/TestVessels/GlideAft/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/GlideFwd/vessel.def)
	set_tests_properties(Shapes.BakeGlide PROPERTIES FIXTURES_SETUP ShapeGlide)
	set_tests_properties(Scenario.ShapeGlideTest PROPERTIES TIMEOUT 180 FIXTURES_REQUIRED ShapeGlide ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1")
	# [r19] the calibration ships (design 19, 12; task 5.3: Tests/Kit/CalibDG, CalibShuttle, written by Creator.Calib) against
	# the stock Delta-glider and Atlantis: lift at 5 degrees and landing speed in the sim. Their shapes' meshes baked first
	foreach(c CalibDG CalibShuttle CalibShuttleStack CalibShuttleStack/ET CalibShuttleStack/SRB)
		configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Kit/${c}/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/${c}/vessel.def COPYONLY)
	endforeach()
	add_test(NAME Kit.BakeCalib COMMAND $<TARGET_FILE:ShapeGenTool> bake ${ORBITER_BINARY_ROOT_DIR}/TestVessels/CalibDG/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/CalibShuttle/vessel.def
		${ORBITER_BINARY_ROOT_DIR}/TestVessels/CalibShuttleStack/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/CalibShuttleStack/ET/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/CalibShuttleStack/SRB/vessel.def)
	set_tests_properties(Kit.BakeCalib PROPERTIES FIXTURES_SETUP CalibShips)
	set_tests_properties(Scenario.CalibLift PROPERTIES TIMEOUT 120 FIXTURES_REQUIRED CalibShips ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1")
	# [r19] (task 6.3) the Shuttle-like stack (Tests/Kit/CalibShuttleStack: the CalibShuttle orbiter on the ext_tank and srb
	# templates, written by Creator.Calib) flown from the Cape to space: the main engines burning the tank's propellant
	set_tests_properties(Scenario.ShuttleToSpace PROPERTIES TIMEOUT 900 FIXTURES_REQUIRED CalibShips ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1")
	# [r19] (task 8.2) the DG lookalike (CalibDG) flies from the Cape's SLF 33 by its controls alone: off the ground within 2 500 m
	# (rotating at the Creator's take-off speed read-out), 60 s hands-off at 3 km within 5 deg of pitch, back to runway 15,
	# touchdown sinking under 3 m/s, nothing lost (damage on)
	set_tests_properties(Scenario.CalibDGFlight PROPERTIES TIMEOUT 900 FIXTURES_REQUIRED CalibShips ENVIRONMENT "ORBITER_DAMAGE=1;ORBITER_NO_SCATTER=1")
	# [r19] design 19 acceptance fix group C: the acceptance tester's DG lookalike (Tests/Kit/AccDGHome, as the hangar saved it)
	# and CalibDG: their control surfaces on at the start, rotating at the Creator's VR read-out (Scenario.SpaceplaneRotate; KitPlane
	# the Legacy plane beside); runway -> orbit -> runway, the entry (Scenario.SpaceplaneEntry)
	configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Kit/AccDGHome/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/AccDGHome/vessel.def COPYONLY)
	add_test(NAME Kit.BakeAccDGHome COMMAND $<TARGET_FILE:ShapeGenTool> bake ${ORBITER_BINARY_ROOT_DIR}/TestVessels/AccDGHome/vessel.def)
	set_tests_properties(Kit.BakeAccDGHome PROPERTIES FIXTURES_SETUP AccDGHome)
	set_tests_properties(Scenario.SpaceplaneRotate PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED "CalibShips;KitPlane;AccDGHome" FIXTURES_SETUP AfcRoundtrip ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1")
	# (the scenario it saved with a spaceplane's control surfaces off, loaded: off - fix round 1)
	add_test(NAME Scenario.SpaceplaneRotateLoad COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/SpaceplaneRotateLoad.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR})
	set_tests_properties(Scenario.SpaceplaneRotateLoad PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED "AfcRoundtrip;CalibShips;KitPlane;AccDGHome" ENVIRONMENT "ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1")
	set_tests_properties(Scenario.SpaceplaneEntry PROPERTIES TIMEOUT 900 FIXTURES_REQUIRED "CalibShips;AccDGHome" ENVIRONMENT "ORBITER_DAMAGE=1;ORBITER_NO_SCATTER=1")
	# vessel definitions' logic scripts (GenericVesselLogic.cpp): the test
	# vessel (Tests/VesselLogic, copied to the build tree's TestVessels/), hooks,
	# state, channels, the sandbox and its limits; the same with full access;
	# the state saved and loaded (the save test writes the scenario the load
	# test runs)
	foreach(f vessel.def logic.lua helper.lua)
		configure_file(${CMAKE_CURRENT_SOURCE_DIR}/VesselLogic/VlogicTest/${f} ${ORBITER_BINARY_ROOT_DIR}/TestVessels/VlogicTest/${f} COPYONLY)
	endforeach()
	set_tests_properties(Scenario.VesselLogicTest PROPERTIES TIMEOUT 120 FIXTURES_SETUP VlogicRoundtrip
		ENVIRONMENT "ORBITER_LOGIC_MAXSTEPS=5;ORBITER_LOGIC_MAXMEM=16;ORBITER_DAMAGE=0")
	add_test(
		NAME "Scenario.VesselLogicFullTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/Tests/VesselLogicTest.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.VesselLogicFullTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_LOGIC_ACCESS=full;VLOGIC_NO_SAVE=1")
	add_test(
		NAME "Scenario.VesselLogicLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/VlogicRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.VesselLogicLoadTest PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED VlogicRoundtrip)
	# the Lua HST sample ported to a definition and a logic script (Vessels/HSTDef) against the sample
	# (its class cfg in TestConfig/Vessels, which only the tests read -
	# ORBITER_CONFIG_PATH - not in Config/Vessels: the scenario builder lists
	# only real classes; ScriptVessel reads its script relative to Config/Vessels)
	set(_hst ${CMAKE_SOURCE_DIR}/Orbitersdk/samples/Lua/HST/HST.lua.cfg)
	set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_hst})
	file(READ ${_hst} _hst_text)
	string(REPLACE "Script = HST.lua.cfg" "Script = ../../TestConfig/Vessels/HST.lua.cfg" _hst_text "${_hst_text}")
	file(WRITE ${ORBITER_BINARY_ROOT_DIR}/TestConfig/Vessels/HST.lua.cfg "${_hst_text}")
	file(REMOVE ${ORBITER_BINARY_ROOT_DIR}/Config/Vessels/HST.lua.cfg) # (where it was copied before)
	set_tests_properties(Scenario.VesselLogicHSTTest PROPERTIES TIMEOUT 180 ENVIRONMENT "ORBITER_DAMAGE=0")
	set_tests_properties(Scenario.WaterSinkTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=1")
	set_tests_properties(Scenario.WaterWarpTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=0")
	# docked stacks (StackBreak.h): crashing - apart at their docks with the
	# damage model on (Damage.StackCrashTest), whole without - and afloat
	# on a calm sea
	set_tests_properties(Scenario.StackCrashTest PROPERTIES TIMEOUT 180)
	set_tests_properties(Scenario.StackFloatTest PROPERTIES TIMEOUT 180 ENVIRONMENT "ORBITER_SEA_WIND=0")
	# the Shuttle's ascent through booster and tank separation (no stack torn apart by staging)
	set_tests_properties(Scenario.StackAscentTest PROPERTIES TIMEOUT 300)
	# [stacks] a staged definition ship (VesselStack.h; the test rocket Tests/Stacks/StackRocket,
	# copied to the build tree's TestVessels/): made on the pad with its stack and flown to
	# orbit by a script pressing Space, saved mid-sequence and loaded (StackFlightLoadTest);
	# a hard landing with a petal dropped as debris (whole with damage off, apart at its
	# joints with it on: Damage.StackDropTest)
	# [panels] the classic panel style's sprite atlas against its art contract (Utils/PanelKit/check_atlas.py)
	find_package(Python3 COMPONENTS Interpreter)
	if (Python3_FOUND)
		add_test(NAME Panels.Atlas COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/Utils/PanelKit/check_atlas.py ${CMAKE_SOURCE_DIR}/Textures/Panels/Classic)
		set_tests_properties(Panels.Atlas PROPERTIES TIMEOUT 120)
		# [relight] the live light model's reference (the lit-sprite shader's twin) and its fixed points
		add_test(NAME Panels.LightModel COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/Utils/PanelKit/lightmodel.py)
		set_tests_properties(Panels.LightModel PROPERTIES TIMEOUT 120)
		# [dgv] the DG-V's DgvHull.h is what its hull (hinges.json, Meshes/DeltaGliderV/dgvb.msh) gives
		add_test(NAME VesselKit.DGVHull COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/Utils/VesselKit/DeltaGliderV/blender/dgv_hull_h.py --check)
		set_tests_properties(VesselKit.DGVHull PROPERTIES TIMEOUT 120)
	endif()
	# [panels] the panel test vessel (Tests/Panels/PanelTest; Input.PanelWidgets)
	configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Panels/PanelTest/vessel.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/PanelTest/vessel.def COPYONLY)
	foreach(f vessel.def s2core.msh payload.msh petal.msh S1/vessel.def S1/s1core.msh B/vessel.def B/booster.msh)
		configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Stacks/StackRocket/${f} ${ORBITER_BINARY_ROOT_DIR}/TestVessels/StackRocket/${f} COPYONLY)
	endforeach()
	# [r19] the crossfeed test (Tests/Stacks/Crossfeed: an orbiter burning its docked tank's propellant; the stack
	# rocket's meshes): burned, separated, the tank deleted mid-burn, the dock broken by impact, saved and loaded
	foreach(f vessel.def ET/vessel.def)
		configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Stacks/Crossfeed/${f} ${ORBITER_BINARY_ROOT_DIR}/TestVessels/Crossfeed/${f} COPYONLY)
	endforeach()
	configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Stacks/StackRocket/s2core.msh ${ORBITER_BINARY_ROOT_DIR}/TestVessels/Crossfeed/s2core.msh COPYONLY)
	configure_file(${CMAKE_CURRENT_SOURCE_DIR}/Stacks/StackRocket/S1/s1core.msh ${ORBITER_BINARY_ROOT_DIR}/TestVessels/Crossfeed/ET/s1core.msh COPYONLY)
	set_tests_properties(Scenario.CrossfeedTest PROPERTIES TIMEOUT 120 FIXTURES_SETUP CrossfeedRoundtrip ENVIRONMENT "ORBITER_NO_SCATTER=1")
	set_tests_properties(Scenario.CrossfeedDeleteTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_NO_SCATTER=1")
	set_tests_properties(Scenario.CrossfeedWarpTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_NO_SCATTER=1")
	set_tests_properties(Scenario.CrossfeedImpactTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_NO_SCATTER=1;ORBITER_DAMAGE=1")
	add_test(
		NAME "Scenario.CrossfeedLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/CrossfeedRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.CrossfeedLoadTest PROPERTIES TIMEOUT 120 FIXTURES_REQUIRED CrossfeedRoundtrip ENVIRONMENT "ORBITER_NO_SCATTER=1;ORBITER_DAMAGE=0")
	set_tests_properties(Scenario.StackFlightTest PROPERTIES TIMEOUT 600 FIXTURES_SETUP StackFlightRoundtrip ENVIRONMENT "ORBITER_NO_SCATTER=1")
	add_test(
		NAME "Scenario.StackFlightLoadTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Tests/StackFlightRoundtrip.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.StackFlightLoadTest PROPERTIES TIMEOUT 600 FIXTURES_REQUIRED StackFlightRoundtrip ENVIRONMENT "ORBITER_NO_SCATTER=1;ORBITER_DAMAGE=0")
	set_tests_properties(Scenario.StackDropTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_NO_SCATTER=1")
	# [stages] the stack held on the launch stand (StandHold.h): still for 30 s, let go once the thrust
	# passes the weight, clean off the stand, the stand put (and with damage on: Damage.StandHoldTest)
	set_tests_properties(Scenario.StandHoldTest PROPERTIES TIMEOUT 180 ENVIRONMENT "ORBITER_NO_SCATTER=1")
	# ... recorded and played back: a jettison replays (StackRecordTest writes the recording StackPlaybackTest plays)
	set_tests_properties(Scenario.StackRecordTest PROPERTIES TIMEOUT 120 FIXTURES_SETUP StackRecording ENVIRONMENT "ORBITER_NO_SCATTER=1;ORBITER_DAMAGE=0")
	add_test(
		NAME "Scenario.StackPlaybackTest"
		COMMAND ${ORBITER_TEST_EXE} "--scenariox=${ORBITER_BINARY_ROOT_DIR}/Scenarios/Playback/StackRecord.scn" "--fixedstep=0.02"
		WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	)
	set_tests_properties(Scenario.StackPlaybackTest PROPERTIES TIMEOUT 120 FIXTURES_REQUIRED StackRecording ENVIRONMENT "ORBITER_NO_SCATTER=1;ORBITER_DAMAGE=0")
	# (the destruction test needs the damage model on)
	set_tests_properties(Scenario.DestructionTest Scenario.FocusLossTest PROPERTIES ENVIRONMENT "ORBITER_DAMAGE=1")
	# (only the overloaded joints break: a vessel breaks up when its core fails)
	set_tests_properties(Scenario.JointBreakupTest PROPERTIES ENVIRONMENT "ORBITER_DAMAGE=1")
	set_tests_properties(Scenario.DGVBurstTest PROPERTIES TIMEOUT 60 ENVIRONMENT "ORBITER_DAMAGE=1")
	# the Shuttle's boosters into the sea at time acceleration, damage model on
	set_tests_properties(Scenario.SrbSplashTest PROPERTIES TIMEOUT 120 ENVIRONMENT "ORBITER_DAMAGE=1")

	# Sound rendered offline from a session (ORBITER_AUDIO_RENDER), then
	# checked by Tests/Audio/analyze.py: 100 steps of 0.02 s, 2 s of sound
	find_package(Python3 COMPONENTS Interpreter)
	if (Python3_FOUND)
		add_test(
			NAME "Audio.Render"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/Delta-glider/Smack!.scn" "--maxframes=100" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Render PROPERTIES TIMEOUT 60 FIXTURES_SETUP AudioRender
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Render.wav;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		add_test(
			NAME "Audio.RenderCheck"
			COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/Tests/Audio/analyze.py "${ORBITER_BINARY_ROOT_DIR}/Audio.Render.wav"
				--duration 2.0 --silent
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.RenderCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioRender)

		# Sound through the air (Tests/Audio/Flyby*.scn, Script/Tests/AudioFlyby.lua):
		# a 440 Hz tone on a delta-glider flown past a listener on the sea.
		# Mach 0.5, 100 m up, overhead at 17.647 s: heard at twice the pitch
		# coming (from the left), two thirds going (to the right), 440 Hz
		# when the sound from overhead arrives, 100 m / 340 m/s later.
		# Mach 2, 1000 m up, overhead at 20 s: silence until the shock cone
		# arrives (22.57 s: 1748 m behind it), a boom then.
		set(AUDIO_ANALYZE ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/Tests/Audio/analyze.py)
		foreach(pass Sub Super)
			add_test(
				NAME "Audio.Flyby${pass}"
				COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Flyby${pass}.scn" "--fixedstep=0.02"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Audio.Flyby${pass} PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioFlyby${pass}
				ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Flyby${pass}.wav;ORBITER_AUDIO_TEST_TONE=SRC;ORBITER_AUDIO_VESSELS=0;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		endforeach()
		set_tests_properties(Audio.FlybySuper PROPERTIES PASS_REGULAR_EXPRESSION "Audio: boom from test tone on SRC at 22\\.5[0-9]")
		add_test(
			NAME "Audio.FlybySubCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.FlybySub.wav" --duration 36.0 --no-clip --no-clicks
				--freq 1:8:860:885 --freq 10:14:860:885 --freq 29:34:290:296
				--cross 440:17.941:0.03:200:1000
				--channel-balance 10:14:-16:-8 --channel-balance 29:34:8:16
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.FlybySubCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioFlybySub)
		add_test(
			NAME "Audio.FlybySuperCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.FlybySuper.wav" --duration 45.0 --no-clip --no-clicks
				--level 0.5:22.45:all:-inf:-90 --level 22.7:24:all:-60:-20
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.FlybySuperCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioFlybySuper)

		# The DeltaGlider V's cabin (Tests/Audio/DGVCabin.scn): its fans follow the cabin pump
		# and the scrubber, the reactors' counts click, CALLOUTS switches the crew's voice
		add_test(
			NAME "Audio.DGVCabin"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/DGVCabin.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.DGVCabin PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioDGVCabin
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.DGVCabin.wav;ORBITER_AUDIO_VESSELS=0;ORBITER_AUDIO_CALLOUTS=1;ORBITER_AUDIO_RADIO=0;ORBITER_DAMAGE=0")
		add_test(
			NAME "Audio.DGVCabinCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.DGVCabin.wav" --no-clip
				--level 1:4.8:all:-80:-66 --level 11:14.8:all:-inf:-100 --level 15.2:19.8:all:-90:-70 --level 23.5:24.8:all:-80:-66
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.DGVCabinCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioDGVCabin)

		# Its cabin player, heard through open hatches and through a shut one
		add_test(
			NAME "Audio.DGVMusic"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/DGVMusic.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.DGVMusic PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioDGVMusic
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.DGVMusic.wav;ORBITER_AUDIO_VESSELS=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_RADIO=0;ORBITER_DAMAGE=0")
		add_test(
			NAME "Audio.DGVMusicCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.DGVMusic.wav" --no-clip
				--level 2:7.8:all:-66:-52 --level 13:19.8:all:-78:-62 --level 21.5:23.8:all:-inf:-100
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.DGVMusicCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioDGVMusic)

		# The cockpit and the vacuum (Tests/Audio/Cockpit.scn, Script/Tests/AudioCockpit.lua):
		# a tone on a delta-glider in orbit, 3 s each: from the cockpit (through
		# the hull), outside (silent when physical, heard when cinematic), the
		# cockpit at 20x (faded out), at 1x (heard again)
		foreach(realism Physical Cinematic)
			add_test(
				NAME "Audio.Cockpit${realism}"
				COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Cockpit.scn" "--fixedstep=0.02"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Audio.Cockpit${realism} PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioCockpit${realism}
				ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Cockpit${realism}.wav;ORBITER_AUDIO_TEST_TONE=SRC;ORBITER_AUDIO_VESSELS=0;ORBITER_AUDIO_REALISM=${realism};ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		endforeach()
		add_test(
			NAME "Audio.CockpitPhysicalCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.CockpitPhysical.wav" --duration 12.0 --no-clip --no-clicks
				--level 0.5:2.8:all:-40:-10 --level 3.5:5.8:all:-inf:-90 --level 6.5:8.8:all:-inf:-90 --level 9.6:11.8:all:-40:-10
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.CockpitPhysicalCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioCockpitPhysical)
		add_test(
			NAME "Audio.CockpitCinematicCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.CockpitCinematic.wav" --duration 12.0 --no-clip --no-clicks
				--level 0.5:2.8:all:-40:-10 --level 3.5:5.8:all:-45:-15 --level 6.5:8.8:all:-inf:-90 --level 9.6:11.8:all:-40:-10
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.CockpitCinematicCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioCockpitCinematic)

		# A vessel's own sounds (VesselSounds): a delta-glider's main engines on
		# KSC's runway heard from 300 m - silent until the roar arrives (full at
		# 2 s, 0.88 s on the way), loud, low; a delta-glider lifting off on the
		# Moon - silent outside, its engines heard in the cockpit
		foreach(scene Takeoff MoonLiftoff)
			add_test(
				NAME "Audio.${scene}"
				COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/${scene}.scn" "--fixedstep=0.02"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Audio.${scene} PROPERTIES TIMEOUT 120 FIXTURES_SETUP Audio${scene}
				ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.${scene}.wav;ORBITER_AUDIO_REALISM=physical;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		endforeach()
		add_test(
			NAME "Audio.TakeoffCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.Takeoff.wav" --duration 12.0 --no-clip
				--level 0.5:2.8:all:-inf:-90 --level 5:11:all:-35:-3 --level 5:11:low:-40:-3
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.TakeoffCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioTakeoff)
		add_test(
			NAME "Audio.MoonLiftoffCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.MoonLiftoff.wav" --duration 12.0 --no-clip
				--level 0.5:5.8:all:-inf:-90 --level 6.5:11.5:all:-40:-6
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.MoonLiftoffCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioMoonLiftoff)

		# A vessel definition's declared sound (VesselDefFx): three definitions
		# alike but for their sound, each firing for 3 s, heard from 300 m -
		# AudioDefPlain, AudioDefTune (its sound block's engine_level 0.1 over a
		# Config/Sound file's 1.0), AudioDefThr (its thruster's sound level 0.1):
		# the second and third some 18 dB under the first (a 20 dB gain step, the
		# listening level's compression; measured -23.0, -41.4, -41.6 dBFS) (the definitions copied
		# into the build tree, not shipped)
		foreach(cls AudioDefPlain AudioDefTune AudioDefThr)
			configure_file(${CMAKE_SOURCE_DIR}/Tests/Audio/DefSound/${cls}.def ${ORBITER_BINARY_ROOT_DIR}/TestVessels/${cls}/vessel.def COPYONLY)
		endforeach()
		configure_file(${CMAKE_SOURCE_DIR}/Tests/Audio/DefSound/AudioDefTune.cfg ${ORBITER_BINARY_ROOT_DIR}/Config/Sound/AudioDefTune.cfg COPYONLY)
		add_test(
			NAME "Audio.DefSound"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/DefSound.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.DefSound PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioDefSound
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.DefSound.wav;ORBITER_AUDIO_REALISM=physical;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		add_test(
			NAME "Audio.DefSoundCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.DefSound.wav" --duration 13.0 --no-clip
				--level 0.2:0.8:all:-inf:-90 --level 2.2:3.8:all:-28:-18 --level 6.2:7.8:all:-46:-37 --level 10.2:11.8:all:-46:-37
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.DefSoundCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioDefSound)

		# Contacts (Vessel::SoundContacts, ContactVoices: the recorded takes of
		# Sound/Contacts, on by default): a delta-glider set down
		# on KSC's runway, heard from 40 m - silent until it touches down (1.28 s),
		# the touchdown's thump, rolling; set down on its belly - the scrape, then
		# silence when it has stopped; set down on the Moon. Docking
		# (Scenarios/Tests/DockingTest): the clunk of A1's docking.
		# Their moments (Audio/Contacts.h, logged): on the runway the main gear's
		# wheels strike, then the nose's, and braking hard from 6 s they are
		# still wheels (no hull, no leg); on its belly the hull, not the gear;
		# the Moon's ground is regolith; docking at its closing speed. (The belly's
		# thud after its release at 1 s: loaded landed with its gear up, it rests
		# on its belly from the start)
		foreach(scene Land Belly Moon)
			add_test(
				NAME "Audio.Contacts${scene}"
				COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Contacts${scene}.scn" "--fixedstep=0.02"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Audio.Contacts${scene} PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioContacts${scene}
				ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Contacts${scene}.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		endforeach()
		set_tests_properties(Audio.ContactsLand PROPERTIES
			PASS_REGULAR_EXPRESSION "contact of LAND: chirp wheel [12] at 1\\.2[0-9]* s.*contact of LAND: impact wheel [12] at 1\\.2[0-9]* s[^\n]*paved.*contact of LAND: impact wheel 0 at 1\\.[23]"
			FAIL_REGULAR_EXPRESSION "contact of LAND: impact (hull|leg|obstacle)")
		set_tests_properties(Audio.ContactsBelly PROPERTIES
			PASS_REGULAR_EXPRESSION "contact of BELLY: impact hull [0-2] at 1\\.[2-4]"
			FAIL_REGULAR_EXPRESSION "contact of BELLY: impact (wheel|leg)")
		set_tests_properties(Audio.ContactsMoon PROPERTIES
			PASS_REGULAR_EXPRESSION "contact of MOON: impact wheel [0-2] at 1\\.[0-9]+ s[^\n]*regolith"
			FAIL_REGULAR_EXPRESSION "contact of MOON: impact [^\n]*(paved|soil)")
		add_test(
			NAME "Audio.ContactsLandCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.ContactsLand.wav" --duration 12.0 --no-clip
				--level 0.3:1.25:all:-inf:-90 --level 1.3:1.6:low:-75:-30 --level 2:5:all:-80:-50
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.ContactsLandCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioContactsLand)
		add_test(
			NAME "Audio.ContactsBellyCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.ContactsBelly.wav" --duration 12.0 --no-clip
				--level 1.25:2:all:-75:-35 --level 4:11:all:-inf:-90
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.ContactsBellyCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioContactsBelly)
		# The sound API (oapiAudio*, Lua's audio table; Script/Tests/AudioApi):
		# sound files on a vessel and the interface, looped, re-pitched,
		# stopped; tune keys; the DG's nose cone's actuator and latch
		file(COPY ${CMAKE_SOURCE_DIR}/Sound/XRSound/assets/XRSound/Default/BeepHigh.wav DESTINATION ${ORBITER_BINARY_ROOT_DIR}/Sound/Tests)
		file(RENAME ${ORBITER_BINARY_ROOT_DIR}/Sound/Tests/BeepHigh.wav ${ORBITER_BINARY_ROOT_DIR}/Sound/Tests/beep.wav)
		add_test(
			NAME "Audio.Api"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Api.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Api PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioApi
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Api.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		add_test(
			NAME "Audio.ApiCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.Api.wav" --duration 29.0 --no-clip
				--level 0.5:0.8:all:-60:-5 --level 1.2:1.9:all:-inf:-80 --level 2.0:2.3:all:-60:-5
				--level 5.3:5.9:all:-inf:-80 --level 8:24:120-200:-80:-20 --level 28:29:all:-inf:-80
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.ApiCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioApi)
		# ... the files decoded in the background as on the device (ORBITER_AUDIO_ASYNC=1):
		# each sound waits for its file, then plays (a step or so later: the same checks;
		# the contacts off - their takes read ahead would hold the decoder while the
		# fixed-step simulation runs many times faster than real time)
		add_test(
			NAME "Audio.ApiAsync"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Api.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.ApiAsync PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioApiAsync
			ENVIRONMENT "ORBITER_AUDIO_ASYNC=1;ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.ApiAsync.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0;ORBITER_AUDIO_CONTACTS=0")
		add_test(
			NAME "Audio.ApiAsyncCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.ApiAsync.wav" --duration 29.0 --no-clip
				--level 0.5:0.8:all:-60:-5 --level 1.2:1.9:all:-inf:-80 --level 2.0:2.3:all:-60:-5
				--level 5.3:5.9:all:-inf:-80 --level 28:29:all:-inf:-80   # (the nose cone's motor: Audio.ApiCheck - here the contacts are off)
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.ApiAsyncCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioApiAsync)
		add_test(
			NAME "Audio.Docking"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/Tests/DockingTest.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Docking PROPERTIES TIMEOUT 120 PASS_REGULAR_EXPRESSION "contact of A1: dock at [0-9.]+ s: 0\\.(1[5-9]|2[0-5])[0-9]* m/s, 1\\.2[0-9]*e\\+04 kg"
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Docking.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		# ... heard in A1's cabin (Tests/Audio/DockVideo.scn, the camera in its
		# cockpit): silent before, the docking's sequence - the ports' blow, the
		# capture latch, 4-8 hooks, the seal - from 15 s, the undocking's from
		# 21 s, silent after (the contacts' takes: Sound/Contacts)
		add_test(
			NAME "Audio.DockingCabin"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/DockVideo.scn" "--fixedstep=0.02" "--maxframes=1400"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.DockingCabin PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioDockingCabin
			PASS_REGULAR_EXPRESSION "contact of A1: docking heard: [0-9]+ one-shots, [4-8] hooks[^\n]*the seal.*contact of A1: undocking heard: [0-9]+ one-shots, [2-4] hooks"
			ENVIRONMENT "DOCK_VIEW=cockpit;ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.DockingCabin.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		add_test(
			NAME "Audio.DockingCabinCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.DockingCabin.wav" --duration 27.0 --no-clip
				--level 10:14.9:all:-inf:-90 --level 15.0:16.6:all:-70:-20 --level 21.0:22.0:all:-70:-20 --level 22.5:25:all:-inf:-90
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.DockingCabinCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioDockingCabin)
		# a part breaking off, a crash (Audio/Contacts.h, logged): the structure
		# test's DROP, dropped from 250 m, flat but its nose 3 deg up - its
		# forward section breaks off on the ground at some 50 m/s, then it is
		# destroyed in the impact, its core overloaded (at some 65 m/s)
		add_test(
			NAME "Audio.Destruction"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/Tests/DestructionTest.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Destruction PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "contact of DROP: break at [0-9.]+ s: [0-9]+ kg, [2-6][0-9]\\.[0-9]+ m/s.*contact of DROP: crash at [0-9.]+ s: [3-6][0-9]\\.[0-9]+ m/s"
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Destruction.wav;ORBITER_AUDIO_LOG=events;ORBITER_DAMAGE=1;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		# an explosion's blast (Effects, BlastSynth): a fuelled DG breaking up
		# 1 km away - silent until its blast arrives, 1001 m / 340 m/s later
		# (frames capped: a script that didn't load would run on)
		add_test(
			NAME "Audio.Blast"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Blast.scn" "--fixedstep=0.02" "--maxframes=600"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Blast PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioBlast PASS_REGULAR_EXPRESSION "Audio: blast heard at 4\\.[45][0-9]* s, 100[0-9] m"
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Blast.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=1;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		add_test(
			NAME "Audio.BlastCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.Blast.wav" --duration 8.0 --no-clip
				--level 0.5:4.3:all:-inf:-50 --level 4.45:4.7:all:-30:0 --level 4.45:5.5:low:-40:0
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.BlastCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioBlast)
		# water (Effects, SplashSynth): the water entry test heard - a ShuttlePB
		# dropped flat at 9 m/s, a delta-glider ditching at 70 m/s: one entry
		# each, at their speeds into the water
		add_test(
			NAME "Audio.Splash"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/Tests/WaterEntryTest.scn" "--fixedstep=0.02" "--maxframes=4000"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Splash PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioSplash PASS_REGULAR_EXPRESSION "DROP into the water at .* 9\\.[0-9] m/s"
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Splash.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		add_test(
			NAME "Audio.SplashCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.Splash.wav" --no-clip --no-clicks --level 0.1:2.0:all:-60:-10
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.SplashCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioSplash)
		# thunder (Effects, ThunderSynth; Lua audio.lightning): a channel 2.8 km
		# off at its nearest - silent until its first sound arrives (8.3 s),
		# then rolling, low
		add_test(
			NAME "Audio.Thunder"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Thunder.scn" "--fixedstep=0.02" "--maxframes=1200"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Thunder PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioThunder PASS_REGULAR_EXPRESSION "Audio: thunder heard at 9\\.[2-4]"
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Thunder.wav;ORBITER_AUDIO_LOG=1;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		add_test(
			NAME "Audio.ThunderCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.Thunder.wav" --duration 20.0 --no-clip
				--level 0.5:9.0:all:-inf:-60 --level 9.2:12:all:-50:0 --level 9.2:14:high:-inf:-60
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.ThunderCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioThunder)
		# the structure creaking (Effects, CreakSynth): a delta-glider pulling up
		# hard 4-8 s, its cockpit - creaks as the load rises and falls, none in
		# steady flight
		add_test(
			NAME "Audio.Creak"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Creak.scn" "--fixedstep=0.02" "--maxframes=700"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Creak PROPERTIES TIMEOUT 120 PASS_REGULAR_EXPRESSION "Audio: creak at [5-7]\\."
			FAIL_REGULAR_EXPRESSION "Audio: (creak|groan) at [1-3]\\."
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Creak.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		# the radio (Radio): the Shuttle's liftoff answered by the ground, a
		# light's round trip and a moment later
		add_test(
			NAME "Audio.Radio"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Ascent.scn" "--fixedstep=0.02" "--maxframes=1500"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Radio PROPERTIES TIMEOUT 300 PASS_REGULAR_EXPRESSION "Audio: radio at ([3-9]|1[0-2])\\.[0-9]+ s: Sound/Voice/Ground/Liftoff"
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Radio.wav;ORBITER_AUDIO_LOG=1;ORBITER_AUDIO_CALLOUTS=1;ORBITER_AUDIO_AMBIENCE=0;ORBITER_DAMAGE=0")
		# the voice's callouts (a takeoff, a descent with the gear up, Mach 1)
		# and XRSound's API on Orbiter's sound (Lua's xrsound)
		add_test(
			NAME "Audio.Callouts"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Callouts.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Callouts PROPERTIES TIMEOUT 300 FIXTURES_SETUP AudioCallouts
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Callouts.wav;ORBITER_AUDIO_CALLOUTS=1;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0;ORBITER_DAMAGE=0")
		add_test(
			NAME "Audio.CalloutsCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.Callouts.wav" --no-clip --no-clicks
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.CalloutsCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioCallouts)
		# ... the lines decoded in the background (as on the device): all of them still said
		add_test(
			NAME "Audio.CalloutsAsync"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Callouts.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.CalloutsAsync PROPERTIES TIMEOUT 300
			ENVIRONMENT "ORBITER_AUDIO_ASYNC=1;ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.CalloutsAsync.wav;ORBITER_AUDIO_CALLOUTS=1;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0;ORBITER_DAMAGE=0")
		# the Relativistic Travel drive's sound: a trip to Mars from an outside camera - heard with
		# cinematic sound (engage, accelerate, decelerate, disengage, in that order), not with physical.
		# (The first trip arrives near frame 6000 - the time acceleration ramps on the wall clock,
		# so a frame or so either way under load: run on past it, its disengage heard)
		add_test(
			NAME "Audio.WarpDriveCinematic"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/Tests/RelTripTest.scn" "--fixedstep=0.02" "--maxframes=6600"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.WarpDriveCinematic PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "warp_engage.flac.*warp_accel.flac.*warp_decel.flac.*warp_disengage.flac"
			ENVIRONMENT "ORBITER_AUDIO_REALISM=cinematic;ORBITER_AUDIO_LOG=events;ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.WarpDrive.wav;ORBITER_AUDIO_AMBIENCE=0")
		add_test(
			NAME "Audio.WarpDrivePhysical"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/Tests/RelTripTest.scn" "--fixedstep=0.02" "--maxframes=6000"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.WarpDrivePhysical PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "RelTripTest: PASS" FAIL_REGULAR_EXPRESSION "warp drive"
			ENVIRONMENT "ORBITER_AUDIO_REALISM=physical;ORBITER_AUDIO_LOG=events;ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.WarpDrivePhysical.wav;ORBITER_AUDIO_AMBIENCE=0")
		# the callout voice: XRSound's default lines in Orbiter's voice (Sound/Voice, through
		# System::FindSound), or XRSound's own recordings
		add_test(
			NAME "Audio.VoiceOrbiter"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Callouts.scn" "--fixedstep=0.02" "--maxframes=100"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.VoiceOrbiter PROPERTIES TIMEOUT 120
			PASS_REGULAR_EXPRESSION "Audio: callout XRSound/Default/Translation.wav at [0-9.]+ plays Sound/Voice/Translation.flac"
			ENVIRONMENT "ORBITER_AUDIO_VOICE=orbiter;ORBITER_AUDIO_LOG=1;ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.VoiceOrbiter.wav;ORBITER_AUDIO_CALLOUTS=1;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0;ORBITER_DAMAGE=0")
		add_test(
			NAME "Audio.VoiceXRSound"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Callouts.scn" "--fixedstep=0.02" "--maxframes=100"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.VoiceXRSound PROPERTIES TIMEOUT 120
			PASS_REGULAR_EXPRESSION "Audio: callout XRSound/Default/Translation.wav at [0-9.]+\n"
			FAIL_REGULAR_EXPRESSION "plays Sound/Voice"
			ENVIRONMENT "ORBITER_AUDIO_VOICE=xrsound;ORBITER_AUDIO_LOG=1;ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.VoiceXRSound.wav;ORBITER_AUDIO_CALLOUTS=1;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0;ORBITER_DAMAGE=0")
		# a cockpit's clicks (in its cabin, at a switch's loudness: physical,
		# quiet in a render) and the interface's
		add_test(
			NAME "Audio.Clicks"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Clicks.scn" "--fixedstep=0.02" "--maxframes=400"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Clicks PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioClicks PASS_REGULAR_EXPRESSION "Audio: click Clicks/switch_on_[1-4].flac \\(cabin\\).*Audio: click Clicks/button_[1-4].flac \\(cabin\\).*Audio: click Clicks/ui_[1-3].flac \\(interface\\)"
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Clicks.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		add_test(
			NAME "Audio.ClicksCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.Clicks.wav" --no-clip
				--level 0.3:0.95:all:-inf:-100 --level 1.0:1.2:all:-95:-70 --level 2.0:2.2:all:-95:-70 --level 3.0:3.15:all:-65:-40
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.ClicksCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioClicks)
		# a crowd: 40 vessels' engines fired together - the voice cap keeps
		# the loudest 32 sources playing, the idle ones stopped
		add_test(
			NAME "Audio.Crowd"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Crowd.scn" "--fixedstep=0.02" "--maxframes=700"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Crowd PROPERTIES TIMEOUT 300 PASS_REGULAR_EXPRESSION "Audio: load [0-9.]+ % \\(worst block [0-9.]+ %\\), 32 sources playing, 408 stopped"
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Crowd.wav;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=0;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		# the music follows the vessel in focus: ground, its breakup
		# (silence), orbit, an approach, deep space, reentry
		add_test(
			NAME "Audio.Music"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Music.scn" "--fixedstep=0.02" "--maxframes=2000"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Music PROPERTIES TIMEOUT 300 FIXTURES_SETUP AudioMusic PASS_REGULAR_EXPRESSION "AudioMusic: all PASS"
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Music.wav;ORBITER_AUDIO_MUSIC=1;ORBITER_AUDIO_LOG=1;ORBITER_DAMAGE=1;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0")
		add_test(
			NAME "Audio.MusicCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.Music.wav" --no-clip --no-clicks
				--level 18:21:all:-45:-20 --level 24:27:all:-50:-20
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.MusicCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioMusic)
		add_test(
			NAME "Audio.Ascent"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/Ascent.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.Ascent PROPERTIES TIMEOUT 300
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Ascent.wav;ORBITER_AUDIO_CALLOUTS=1;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0;ORBITER_DAMAGE=0")
		add_test(
			NAME "Audio.XRSound"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Audio/XRSound.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.XRSound PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioXRSound
			ENVIRONMENT "ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.XRSound.wav;ORBITER_AUDIO_CALLOUTS=0;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0;ORBITER_DAMAGE=0")
		add_test(
			NAME "Audio.XRSoundCheck"
			COMMAND ${AUDIO_ANALYZE} "${ORBITER_BINARY_ROOT_DIR}/Audio.XRSound.wav" --duration 10.0 --no-clip
				--level 0.3:0.9:all:-inf:-80 --level 1.0:1.3:all:-60:-5 --level 2.2:2.9:all:-60:-5
				--level 3.15:3.45:all:-inf:-80 --level 5.4:5.9:all:-inf:-80 --level 6.0:6.3:all:-60:-5
				--level 7.3:8.9:all:-inf:-80
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Audio.XRSoundCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioXRSound)
	endif()

	# Launchpad (in the Vulkan client's window, rendered offscreen; needs a
	# Vulkan device): a scenario launched twice, returning to the launchpad.
	# (These tests leave out the simulated sky, ORBITER_VK_SKY=0: its data,
	# Config/CSphere/Sky, are built locally by Utils/SkyKit.)
	if (ORBITER_HEADLESS AND ORBITER_BUILD_VULKANCLIENT)
		add_test(
			NAME "Launchpad.Cycle"
			COMMAND ${ORBITER_TEST_EXE} "--maxframes=30"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Launchpad.Cycle PROPERTIES TIMEOUT 120
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_LAUNCHPAD_AUTO=Delta-glider/Smack!;ORBITER_LAUNCHPAD_RUNS=2"
			PASS_REGULAR_EXPRESSION "Launchpad: session 2 closed")
		# the scenario builder (Src/Platform/posix/ScenarioBuilder.h): a scenario
		# with a ship of each kind of start (a pad, a runway, the surface, an
		# orbit, beside another ship) written and launched; its script
		# (Script/Tests/BuilderTest.lua, run by the test's configuration) checks
		# where the ships are
		add_test(
			NAME "Launchpad.Builder"
			COMMAND ${ORBITER_TEST_EXE} "--maxframes=40"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Launchpad.Builder PROPERTIES TIMEOUT 120
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_LAUNCHPAD_BUILD=BuilderTest;ORBITER_BUILDER_CHECK=1"
			PASS_REGULAR_EXPRESSION "Scenario builder: check passed"
			FAIL_REGULAR_EXPRESSION "Scenario builder: check failed")

		# [basebuilder] the launchpad's Worlds page (Src/Platform/posix/WorldsPage.h): new worlds from
		# a scenario and from a fresh start, flown, a quicksave, rename (and a refused name), delete
		add_test(
			NAME "Launchpad.Worlds"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				"-DTEMPLATES=${CMAKE_CURRENT_SOURCE_DIR}/Worlds/Templates" -P ${CMAKE_CURRENT_SOURCE_DIR}/Launchpad/WorldsTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Launchpad.Worlds PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "WorldsTest: passed" FAIL_REGULAR_EXPRESSION "WorldsTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=6;ORBITER_WORLDS_DIR=TestWorlds2;ORBITER_VESSEL_PATH=TestVessels;ORBITER_WORLD_AUTOSAVE_MIN=0;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Launchpad/Worlds.input")

		# [start] the program as a player starts it: their world, on its map (Src/Platform/posix/WorldShell.h)
		add_test(
			NAME "Launchpad.Player"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				"-DTEMPLATES=${CMAKE_CURRENT_SOURCE_DIR}/Worlds/Templates" -P ${CMAKE_CURRENT_SOURCE_DIR}/Launchpad/PlayerTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Launchpad.Player PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "PlayerTest: passed" FAIL_REGULAR_EXPRESSION "PlayerTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_NO_SCATTER=1;ORBITER_NO_SAVE=1;ORBITER_WORLDS_DIR=TestWorlds3;ORBITER_WORLD_AUTOSAVE_MIN=0;ORBITER_KEYS=Kerbal;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Launchpad/Player.input")

		# [edit] a ship changed on the map, put by another one; the map's clock (Src/Platform/posix/WorldShellEdit.cpp, WorldShellTime.cpp)
		set(_editWorlds 4)
		foreach(_edit ShipEdit ShipMeet WorldTime WorldMission StarSystems)
			add_test(
				NAME "Launchpad.${_edit}"
				COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}" "-DSCRIPT=${_edit}" "-DWORLDS=TestWorlds${_editWorlds}"
					-P ${CMAKE_CURRENT_SOURCE_DIR}/Launchpad/ShipEditTest.cmake
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Launchpad.${_edit} PROPERTIES TIMEOUT 250
				PASS_REGULAR_EXPRESSION "ShipEditTest: passed" FAIL_REGULAR_EXPRESSION "ShipEditTest: failed"
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_NO_SCATTER=1;ORBITER_NO_SAVE=1;ORBITER_WORLDS_DIR=TestWorlds${_editWorlds};ORBITER_WORLD_AUTOSAVE_MIN=0;ORBITER_KEYS=Kerbal;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Launchpad/${_edit}.input")
			math(EXPR _editWorlds "${_editWorlds} + 1")
		endforeach()

		# FSR 4 as the upscaler (the default: OVP/VulkanClient/Fsr4.h): a session runs and
		# ends with it - or, where FSR 4 is not built in or the graphics card is
		# given none, with FSR 3 in its place (the test says which)
		add_test(
			NAME "Vulkan.Fsr4"
			COMMAND ${CMAKE_COMMAND}
				"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				"-DSCN=${CMAKE_SOURCE_DIR}/Tests/Input/Orbit.scn"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Fsr4Test.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Vulkan.Fsr4 PROPERTIES TIMEOUT 180
			PASS_REGULAR_EXPRESSION "Fsr4Test: passed"
			FAIL_REGULAR_EXPRESSION "Fsr4Test: failed")
		# [basebuilder] live base edits seen in the client: the base's visual and the terrain rebuilt
		add_test(
			NAME "Vulkan.BaseEditView"
			COMMAND ${CMAKE_COMMAND}
				"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				"-DSCN=${CMAKE_SOURCE_DIR}/Scenarios/Tests/Vulkan/BaseEditView.scn"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/BaseEditView.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Vulkan.BaseEditView PROPERTIES TIMEOUT 420
			PASS_REGULAR_EXPRESSION "BaseEditView: passed"
			FAIL_REGULAR_EXPRESSION "BaseEditView: failed")
		# the camera jumps to another star system as a ship is launched there, with the
		# galaxy sky on: its new bake and the new planet's clouds (GPU deadlock once)
		add_test(
			NAME "Vulkan.SkyJumpView"
			COMMAND ${CMAKE_COMMAND}
				"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				"-DSCN=${CMAKE_SOURCE_DIR}/Scenarios/Tests/Vulkan/SkyJumpView.scn"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/SkyJumpView.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Vulkan.SkyJumpView PROPERTIES TIMEOUT 150
			PASS_REGULAR_EXPRESSION "SkyJumpView: passed"
			FAIL_REGULAR_EXPRESSION "SkyJumpView: failed")
		# a start on the Moon, then a switch to the Cape: the far city's tiles made and drawn, away
		# and the session's end while they are being made (a crash once: their buffers not mapped)
		add_test(
			NAME "Vulkan.FarCityView"
			COMMAND ${CMAKE_COMMAND}
				"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				"-DSCN=${CMAKE_SOURCE_DIR}/Scenarios/Tests/Vulkan/FarCityView.scn"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/FarCityView.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Vulkan.FarCityView PROPERTIES TIMEOUT 120
			PASS_REGULAR_EXPRESSION "FarCityView: passed"
			FAIL_REGULAR_EXPRESSION "FarCityView: failed")
		# [basebuilder] M5: the builder mode in the Vulkan client (ghosts, gizmo, edit frames under 50 ms)
		add_test(
			NAME "Vulkan.BuilderView"
			COMMAND ${CMAKE_COMMAND}
				"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				"-DSCN=${CMAKE_SOURCE_DIR}/Scenarios/Tests/Vulkan/BuilderView.scn"
				"-DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/BuilderView.input"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/BuilderView.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Vulkan.BuilderView PROPERTIES TIMEOUT 420
			PASS_REGULAR_EXPRESSION "BuilderView: passed"
			FAIL_REGULAR_EXPRESSION "BuilderView: failed")
		# [basebuilder] M7: a floating base over Jupiter drawn from within its cloud decks (not marched through)
		find_package(Python3 COMPONENTS Interpreter)
		if (Python3_FOUND)
			add_test(
				NAME "Vulkan.FloatingDeckView"
				COMMAND ${CMAKE_COMMAND}
					"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
					"-DSCN=${CMAKE_SOURCE_DIR}/Scenarios/Tests/Vulkan/FloatingDeckView.scn"
					"-DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/FloatingDeckView.input"
					"-DPY=${Python3_EXECUTABLE}" "-DCHECK=${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/FloatingDeckView.py"
					-P ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/FloatingDeckView.cmake
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.FloatingDeckView PROPERTIES TIMEOUT 330
				PASS_REGULAR_EXPRESSION "FloatingDeckView: passed"
				FAIL_REGULAR_EXPRESSION "FloatingDeckView: failed")
			# [basebuilder] M8: ground patches and roads drawn (a pad left intact under them; Earth's roads marked)
			add_test(
				NAME "Vulkan.GroundMarkView"
				COMMAND ${CMAKE_COMMAND}
					"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
					"-DSCN=${CMAKE_SOURCE_DIR}/Scenarios/Tests/Vulkan/GroundMarkView.scn"
					"-DPY=${Python3_EXECUTABLE}" "-DCHECK=${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/GroundMarkView.py"
					-P ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/GroundMarkView.cmake
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.GroundMarkView PROPERTIES TIMEOUT 430
				PASS_REGULAR_EXPRESSION "GroundMarkView: passed"
				FAIL_REGULAR_EXPRESSION "GroundMarkView: failed")
			# [basebuilder] M9: the corridor, launch mount and walkway kits drawn
			add_test(
				NAME "Vulkan.KitArtView"
				COMMAND ${CMAKE_COMMAND}
					"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
					"-DSCN=${CMAKE_SOURCE_DIR}/Scenarios/Tests/Vulkan/KitArtView.scn"
					"-DPY=${Python3_EXECUTABLE}" "-DCHECK=${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/KitArtView.py"
					-P ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/KitArtView.cmake
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.KitArtView PROPERTIES TIMEOUT 430
				PASS_REGULAR_EXPRESSION "KitArtView: passed"
				FAIL_REGULAR_EXPRESSION "KitArtView: failed")
			# a vessel's outside camera leaves nothing behind in the main view: the
			# cockpit's page the same from frame to frame
			add_test(
				NAME "Vulkan.ViewerFrames"
				COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/ViewerFrames.py ${CMAKE_CURRENT_BINARY_DIR}/ViewerFrames
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.ViewerFrames PROPERTIES TIMEOUT 300
				ENVIRONMENT "ORBITER_VK_SKY=0;ORBITER_BUILD=${ORBITER_BINARY_ROOT_DIR}"
				PASS_REGULAR_EXPRESSION "ViewerFrames: passed"
				FAIL_REGULAR_EXPRESSION "ViewerFrames: failed")
			# the exposure in a cockpit at night: one level for a page, whatever was
			# looked at before
			add_test(
				NAME "Vulkan.CockpitLevel"
				COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/CockpitLevel.py ${CMAKE_CURRENT_BINARY_DIR}/CockpitLevel
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.CockpitLevel PROPERTIES TIMEOUT 300
				ENVIRONMENT "ORBITER_VK_SKY=0;ORBITER_BUILD=${ORBITER_BINARY_ROOT_DIR}"
				PASS_REGULAR_EXPRESSION "CockpitLevel: passed"
				FAIL_REGULAR_EXPRESSION "CockpitLevel: failed")
			# a reentry's glowing gas past the windows of a ship's own cockpit, and none in orbit
			add_test(
				NAME "Vulkan.PlasmaCockpit"
				COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/PlasmaCockpit.py ${CMAKE_CURRENT_BINARY_DIR}/PlasmaCockpit
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.PlasmaCockpit PROPERTIES TIMEOUT 400
				ENVIRONMENT "ORBITER_VK_SKY=0;ORBITER_BUILD=${ORBITER_BINARY_ROOT_DIR}"
				PASS_REGULAR_EXPRESSION "PlasmaCockpit: passed"
				FAIL_REGULAR_EXPRESSION "PlasmaCockpit: failed")
			# the shock waves about a ship at Mach 1.65, none at Mach 0.7
			add_test(
				NAME "Vulkan.Shocks"
				COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/Shocks.py $<TARGET_FILE:${OrbiterTgt}> ${CMAKE_CURRENT_BINARY_DIR}/Shocks
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.Shocks PROPERTIES TIMEOUT 300
				PASS_REGULAR_EXPRESSION "Shocks: passed"
				FAIL_REGULAR_EXPRESSION "Shocks: failed")
			# the pilot's head on its spring, the switches clicked where they are drawn
			add_test(
				NAME "Vulkan.HeadView"
				COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/HeadView.py ${CMAKE_CURRENT_BINARY_DIR}/HeadView
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.HeadView PROPERTIES TIMEOUT 400
				ENVIRONMENT "ORBITER_VK_SKY=0;ORBITER_BUILD=${ORBITER_BINARY_ROOT_DIR}"
				PASS_REGULAR_EXPRESSION "HeadView: passed"
				FAIL_REGULAR_EXPRESSION "HeadView: failed")
			# the long trail a reentry leaves: its length, at rest in the air, gone when the ship is put elsewhere
			add_test(
				NAME "Vulkan.ReentryTrail"
				COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/ReentryTrail.py ${CMAKE_CURRENT_BINARY_DIR}/ReentryTrail
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.ReentryTrail PROPERTIES TIMEOUT 400
				ENVIRONMENT "ORBITER_VK_SKY=0;ORBITER_BUILD=${ORBITER_BINARY_ROOT_DIR}"
				PASS_REGULAR_EXPRESSION "ReentryTrail: passed"
				FAIL_REGULAR_EXPRESSION "ReentryTrail: failed")
			# from Shackleton into the night: ship, ground and stars readable all the way, no jump
			add_test(
				NAME "Vulkan.NightCross"
				COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/NightCross.py ${CMAKE_CURRENT_BINARY_DIR}/NightCross
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Vulkan.NightCross PROPERTIES TIMEOUT 400
				ENVIRONMENT "ORBITER_VK_SKY=1;ORBITER_BUILD=${ORBITER_BINARY_ROOT_DIR}"
				PASS_REGULAR_EXPRESSION "NightCross: passed"
				FAIL_REGULAR_EXPRESSION "NightCross: failed")
		endif()
		# [basebuilder] ground cleared by a base's pieces: only the client's cells near the change refreshed
		add_test(
			NAME "Vulkan.BaseClearView"
			COMMAND ${CMAKE_COMMAND}
				"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				"-DSCN=${CMAKE_SOURCE_DIR}/Scenarios/Tests/Vulkan/BaseClearView.scn"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Vulkan/BaseClearView.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Vulkan.BaseClearView PROPERTIES TIMEOUT 420
			PASS_REGULAR_EXPRESSION "BaseClearView: passed"
			FAIL_REGULAR_EXPRESSION "BaseClearView: failed")
		# (FSR 3 asked for: FSR 4 is the default)
		add_test(
			NAME "Vulkan.Fsr3"
			COMMAND ${CMAKE_COMMAND}
				"-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				"-DSCN=${CMAKE_SOURCE_DIR}/Tests/Input/Orbit.scn" -DUPSCALER=fsr3
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Fsr4Test.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Vulkan.Fsr3 PROPERTIES TIMEOUT 180
			PASS_REGULAR_EXPRESSION "Fsr4Test: passed"
			FAIL_REGULAR_EXPRESSION "Fsr4Test: failed")

		# [subpanel] the classic panel's frames as sub-panels with fasteners and lens glass (ART-SPEC v2, section 4),
		# and the same panel from an atlas without those sprites (ORBITER_PANEL_NO_EXTRAS: outlines, as before)
		foreach(extras 1 0)
			if (extras)
				set(sub_name Panels.Subpanels)
				set(sub_env "")
			else()
				set(sub_name Panels.SubpanelsFallback)
				set(sub_env ";ORBITER_PANEL_NO_EXTRAS=1")
			endif()
			add_test(
				NAME ${sub_name}
				COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Input/PanelWidgets.scn" "--fixedstep=0.02"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(${sub_name} PROPERTIES TIMEOUT 120
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Panels/Subpanels.input${sub_env}")
		endforeach()

		# Scripted mouse and keyboard input (Tests/Input/*.input, see
		# OVP/VulkanClient/TestInput.h): the map view and the instant replay
		file(GLOB InputTests "${CMAKE_SOURCE_DIR}/Tests/Input/*.input")
		foreach(InputTest ${InputTests})
			get_filename_component(test_name ${InputTest} NAME_WE)
			# the scene: <test>.scn if there is one, else Orbit.scn
			set(InputScene "${CMAKE_SOURCE_DIR}/Tests/Input/Orbit.scn")
			if (EXISTS "${CMAKE_SOURCE_DIR}/Tests/Input/${test_name}.scn")
				set(InputScene "${CMAKE_SOURCE_DIR}/Tests/Input/${test_name}.scn")
			endif()
			# (in real time: what is worked out in the background, which fixed-step runs wait for)
			set(InputStep "--fixedstep=0.02")
			if (test_name STREQUAL "WarpPlanAhead")
				set(InputStep)
			endif()
			add_test(
				NAME "Input.${test_name}"
				COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${InputScene}" ${InputStep}
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			# (the others were written with the Orbiter layout)
			set(InputKeys Orbiter)
			if (test_name MATCHES "^(Keys|GroundSteer)$")
				set(InputKeys Kerbal)
			endif()
			set_tests_properties(Input.${test_name} PROPERTIES TIMEOUT 120
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_KEYS=${InputKeys};ORBITER_VK_TEST_INPUT=${InputTest}")
		endforeach()
		set_tests_properties(Input.DGVMascot PROPERTIES TIMEOUT 300) # (four minutes of flight)

		# [basebuilder] M6 the last ship lost in a world: the launch dialog opens by itself
		# (the test world WLaunchUi, Tests/Worlds/Templates)
		add_test(
			NAME "Input.LaunchLost"
			COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${ORBITER_BINARY_ROOT_DIR}/TestWorlds/WLaunchUi/Saves/start.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Input.LaunchLost PROPERTIES TIMEOUT 120 FIXTURES_REQUIRED WorldFixture
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_WORLDS_DIR=TestWorlds;ORBITER_WORLD_AUTOSAVE_MIN=0;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Input/World/LaunchLost.input")

		# The scenes that start on a surface: their ship can leave it with the fuel it has
		foreach(_scene "Exoplanets/TRAPPIST-1 e - On the shore" "Sky/Lunar night")
			string(REGEX REPLACE "^[^/]*/|[^A-Za-z0-9/]" "" _sceneName "${_scene}")
			string(REPLACE "/" "" _sceneName "${_sceneName}")
			add_test(
				NAME "Input.LiftOff.${_sceneName}"
				COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${CMAKE_SOURCE_DIR}/Scenarios/${_scene}.scn" "--fixedstep=0.02"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties("Input.LiftOff.${_sceneName}" PROPERTIES TIMEOUT 120
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_KEYS=Orbiter;ORBITER_NO_SAVE=1;ORBITER_LOG=${ORBITER_BINARY_ROOT_DIR}/Testing/logs/Input.LiftOff.${_sceneName}.log;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Input/Scenes/LiftOff.input")
		endforeach()

		# [creator] Creator mode (Src/Orbiter/Creator, Src/Platform/posix/CreatorPage.h),
		# driven by scripted input (Tests/Creator/*.input; Tests/Creator/CreatorTest.cmake
		# makes the ship's folder in TestVessels fresh and removes it after):
		# the hangar on a test ship, and a new ship made on the launchpad, flown, back
		add_test(
			NAME "Creator.Hangar"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=CreatorEdit "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/CreatorEdit"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Hangar PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_CREATOR_HANGAR=CreatorEdit;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Hangar.input")
		# [m0] the hangar on a ship whose CG comes from an "inertia": "auto"
		# part: the marks sit on the live ship's elements; part frames, rotate
		add_test(
			NAME "Creator.HangarAuto"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=CreatorAuto "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/CreatorAuto"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.HangarAuto PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_CREATOR_HANGAR=CreatorAuto;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/HangarAuto.input")
		# [stages] the Stages workbench on a two-stage ship (Tests/Creator/CreatorStages) in the
		# orbit hangar: two groups, the sequence written from the stack, a member's definition
		# edited, the sequence run (two vessels), Save writes both, reopened: the same tree; the pad
		add_test(
			NAME "Creator.StagesHangar"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=CreatorStages "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/CreatorStages"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.StagesHangar PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_CREATOR_HANGAR=CreatorStages:orbit;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/StagesHangar.input")
		add_test(
			NAME "Creator.NewShip"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=CreatorNew -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.NewShip PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/NewShip.input")
		# [build] the Build workbench (Src/Orbiter/Creator/Build.h): a new ship from parts on the
		# pad, three clicks build pod, tank and engine, ] makes the tank bigger, x4 legs on its
		# hull, undo and redo, Save (the attach tree), flown from the pad by the throttle keys
		add_test(
			NAME "Creator.Build"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=KitBuild -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Build PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Build.input")
		# [impl16] staging through the UI: x4 side decouplers, x4 boosters in one click, the steps written
		# at once (a drop card in Stages), the pod's Delete asks first
		add_test(
			NAME "Creator.Staging"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=KitStaging -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Staging PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Staging.input")
		# [impl17] the third acceptance playtest's two crashes on the tester's ship (Tests/Creator/Kestrel):
		# Checks' Fix it "Write the steps from the decouplers", then a step dragged on the Stages page;
		# MALLOC_PERTURB_: a panel reading what its own edit freed fails at once
		add_test(
			NAME "Creator.Crashes"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Kestrel "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/Kestrel" -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Crashes PROPERTIES TIMEOUT 300 RESOURCE_LOCK CreatorKestrel
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=Kestrel;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Crashes.input")
		# [impl17] autosave: the game killed mid-edit (SIGKILL) and opened again, three times
		# (Tests/Creator/AutosaveTest.cmake): the saved def untouched by each kill, the draft offered
		# back, Restore + Save, then Discard
		add_test(
			NAME "Creator.Autosave"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Kestrel "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/Kestrel" "-DSRC=${CMAKE_SOURCE_DIR}/Tests/Creator"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/AutosaveTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Autosave PROPERTIES TIMEOUT 600 RESOURCE_LOCK CreatorKestrel
			PASS_REGULAR_EXPRESSION "AutosaveTest: passed" FAIL_REGULAR_EXPRESSION "AutosaveTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=Kestrel;ORBITER_CREATOR_DIR=TestVessels")
		# [impl18] plain clicks place a decoupler under the tank placed last; a mid-stack tank's Delete offers
		# "Only this part" and the stack joins up
		add_test(
			NAME "Creator.Placement"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=KitPlace -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Placement PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Placement.input")
		# [shape-edit] shape editing (Src/Orbiter/Creator/ShapeEdit.h): a fuselage placed, opened in shape
		# editing, a section split in, its width handle dragged: mass and hulls change; undo
		add_test(
			NAME "Creator.ShapeEdit"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=ShapeEdit -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.ShapeEdit PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/ShapeEdit.input")
		# [panes19] design 19, 7.1: Shape mode's four flat panes - drawn, wheel zoom with the shared scale (Section's
		# own zoom, joined by its link), F fits, a handle dragged in the Section pane, undo, Esc back to Assemble
		add_test(
			NAME "Creator.ShapePanes19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=ShapePanes19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.ShapePanes19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/ShapePanes.input")
		# [shapeops19] design 19, 7.2: a fuselage turned into points on entering Shape mode (one undo step), a silhouette
		# dragged in Side, a point in Section, undo, F ignored while held, Esc, undo past its making leaves Shape mode
		add_test(
			NAME "Creator.ShapeEdit19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=ShapeEdit19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.ShapeEdit19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/ShapeEdit19.input")
		# [shapeops19] fix1: the Assemble | Shape switch at 1280x720; E and the inspector's Edit shape too
		add_test(
			NAME "Creator.ShapeSwitch19S"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=ShapeSw19S -DWINDOW=1280x720 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.ShapeSwitch19S PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/ShapeSwitch19S.input")
		# [4.3 fix1] a vertical fin's planform handles and control grips in Side (where it is face-on)
		add_test(
			NAME "Creator.ShapeFin19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=ShapeFin19 "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/ShapeFin19" -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.ShapeFin19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=ShapeFin19;ORBITER_CREATOR_DIR=TestVessels;ORBITER_VESSEL_PATH=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/ShapeFin19.input")
		# [4.3 fix1] a fairing on a tank's free ring, its tip dragged in Side
		add_test(
			NAME "Creator.ShapeKinds19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Kinds19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.ShapeKinds19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/ShapeKinds19.input")
		# [refimg19] Shape mode's reference images: loaded under Side, a bad path refused, scaled by two points, copied
		# into the ship's folder on Save (the test drawing copied into the build's TestData/)
		configure_file (${CMAKE_CURRENT_SOURCE_DIR}/Creator/ref_dg_side.png ${ORBITER_BINARY_ROOT_DIR}/TestData/ref_dg_side.png COPYONLY)
		add_test(
			NAME "Creator.RefImage19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=RefImage19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.RefImage19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/RefImage19.input")
		# [camera19] design 19, 6.2: the camera never loses the ship - after a delete, an undo and an axes
		# switch the ship is in the view; 40 wheel notches in stop with the eye outside the hull
		add_test(
			NAME "Creator.Camera19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Camera19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Camera19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Camera19.input")
		# [r19] design 19, 6.3: placing - a click holds, a drag from the bin places on release, every fitting
		# free node drawn, a 64 px snap, the fallback's ghost and a click (never silent)
		add_test(
			NAME "Creator.Placement19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Placement19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Placement19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Placement19.input")
		# [r19] design 19, 6.3 (task 5.2): surface attach for shaped parts - the DG wing dragged onto the DG body with
		# Mirror makes a pair, its root buried; a nacelle sticks on the side
		add_test(
			NAME "Creator.Surface19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Surface19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Surface19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Surface19.input")
		# [r19] design 19, 7.6 (task 8.1): New ship asks Spaceplane or Rocket and the tech level; a spaceplane opens in
		# Build on the Airframe group, the runway its start, the spaceplane guide (fuselage, wings) and its one line in Shape mode
		add_test(
			NAME "Creator.NewPlane19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=NewPlane19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.NewPlane19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/NewPlane19.input")
		# [accfixD] design 19 acceptance, group D: the tester's DG placements replayed - the nose gear clicked on the belly's edge in
		# the side view snaps onto the centre plane and hangs plumb, the main pair too; a plain click types into a number field; the
		# bin's search holds what was typed; the bin keeps its scroll per group
		add_test(
			NAME "Creator.AccPlace19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=AccPlace19 -DWINDOW=1920x1080 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.AccPlace19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/AccPlace19.input")
		# [accfixD] the tester's Shuttle-like stack placements replayed: the single fin upright on the centre plane, the side
		# decoupler under the orbiter square to it, the tank on it parallel, Mirror boosters on the mirrored decoupler, the tank's
		# typed length resizing it about its attach node with its set kept
		add_test(
			NAME "Creator.AccPlaceShuttle19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=AccPlaceShuttle19 -DWINDOW=1920x1080 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.AccPlaceShuttle19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/AccPlaceShuttle19.input")
		# [r19] task 6.4: a stack flies upright from the hangar pad. The Shuttle-like stack (Kit.BakeCalib's baked
		# TestVessels/CalibShuttleStack, its classes renamed: StackPad19, StackPad19/ET, StackPad19/SRB - never the
		# calibration ship's own folder, which Scenario.ShuttleToSpace flies) opened in the hangar and flown from the pad;
		# the test's pilot (Script/Tests/StackPad19Pilot.lua) holds its nose up once it is off the stand
		add_test(
			NAME "Creator.StackPad19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=StackPad19 "-DFIXTURE=${ORBITER_BINARY_ROOT_DIR}/TestVessels/CalibShuttleStack" -DFIXTURE_CLASS=CalibShuttleStack
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.StackPad19 PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED CalibShips
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=1;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_CREATOR_HANGAR=StackPad19;ORBITER_CREATOR_FLIGHT_SCRIPT=Tests/StackPad19Pilot;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/StackPad19.input")
		# [r19] task 6.6: a stack stands upright in the hangar wherever it is shown (Ground, Pad; Orbit has nothing to
		# stand on), and the marks the hangar draws sit on the parts drawn (the stack, and CalibDG: every ship). Own
		# classes (Stack66, MarksDG66): the fixtures' folders (Kit.BakeCalib's) are never touched
		add_test(
			NAME "Creator.Stack66"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Stack66 "-DFIXTURE=${ORBITER_BINARY_ROOT_DIR}/TestVessels/CalibShuttleStack" -DFIXTURE_CLASS=CalibShuttleStack
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Stack66 PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED CalibShips
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_CREATOR_HANGAR=Stack66;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Stack66.input")
		add_test(
			NAME "Creator.MarksDG66"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=MarksDG66 "-DFIXTURE=${ORBITER_BINARY_ROOT_DIR}/TestVessels/CalibDG" -DFIXTURE_CLASS=CalibDG
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.MarksDG66 PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED CalibShips
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_CREATOR_HANGAR=MarksDG66;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/MarksDG66.input")
		# [accfixE] design 19 acceptance, group E (M3): the tester's DG lookalike (Kit.BakeAccDGHome's TestVessels/AccDGHome
		# under its own class, AccMfdE) opened from the launchpad (over its backdrop session) and flown from the runway three
		# times, back to the hangar between: in each flight its Orbit MFD is on Earth (the tester's was on Europa: the MFDs'
		# saved state outlived its session)
		add_test(
			NAME "Creator.MfdRef19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=AccMfdE "-DFIXTURE=${ORBITER_BINARY_ROOT_DIR}/TestVessels/AccDGHome" -DFIXTURE_CLASS=AccDGHome
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.MfdRef19 PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED AccDGHome
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/MfdRef19.input")
		# [accfixA] design 19 acceptance, group A: a stack a player builds in the hangar (one ship, its stages on decouplers:
		# Tests/Creator/AccStack19, the tester's AccShuttle without the hand rotation of its root, under its own class)
		# stands on its tail, nose up, on the Ground and the Pad, starts upright on the launch stand from Fly, and keeps the
		# Fly card's fuel there
		add_test(
			NAME "Creator.AccStack19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=AccStack19 "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/AccStack19"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.AccStack19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_CREATOR_HANGAR=AccStack19;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/AccStack19.input")
		# [accfixB] design 19 acceptance, group B (B2): the tester's stack built the Shuttle way (Tests/Creator/AccStackB19:
		# three SSMEs on the "Shuttle orbiter" template's engine nodes; written by Creator.Kit "[accfixB]"): Checks offers
		# "Point the main engines through the centre of gravity" and applies it only when clicked; Shape mode's Nodes tab
		# places an engine node in a flat pane; flown from the pad with no steering, it climbs past 1 km near the vertical
		add_test(
			NAME "Creator.AccStackB19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=AccStackB19 "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/AccStackB19"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.AccStackB19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_CREATOR_HANGAR=AccStackB19;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/AccStackB19.input")
		# [gizmo19] one Select tool with a move/rotate gizmo (design 19, 6.3): the nudge keys, the gizmo's arrow, a
		# surface part dragged by its body, Ctrl+D, H and Alt+H, X-ray
		add_test(
			NAME "Creator.Gizmo19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Gizmo19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Gizmo19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Gizmo19.input")
		# [B1] a saved kit ship opened again from the launchpad (pad, ground, orbit) is made from its definition
		add_test(
			NAME "Creator.Reopen19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Reopen19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Reopen19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Reopen19.input")
		# [B1] a staged ship's definitions saved together or not at all (an error in a member: none written)
		add_test(
			NAME "Creator.SaveStack19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=CreatorStages "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/CreatorStages"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.SaveStack19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_CREATOR_HANGAR=CreatorStages:orbit;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/SaveStack19.input")
		# [refimg19] 4.4 fix1: a staged ship's reference images copied into its folder on Save (its own copy of the
		# two-stage test ship, class RefStages19)
		add_test(
			NAME "Creator.RefStages19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=RefStages19 "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/RefStages19"
				-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.RefStages19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_CREATOR_HANGAR=RefStages19:orbit;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/RefStages19.input")
		# [r19] symmetry (design 19, 6.4): a wing shape Mirror by itself off the centre plane, Make independent
		add_test(
			NAME "Creator.Symmetry19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Symmetry19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Symmetry19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Symmetry19.input")
		# [r19] a set inferred by where its copies hang (Tests/Creator/Boosters19: KitBoosters under its own class -
		# the test removes its folder after, and TestVessels/KitBoosters is the Kit scenarios'): Delete asks, one or all
		add_test(
			NAME "Creator.Symmetry19B"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Boosters19 "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/Boosters19" -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Symmetry19B PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=Boosters19;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Symmetry19B.input")
		# [merge] the tech level in Build's ship card; a mass typed at the Full level on a Real ship pinned
		add_test(
			NAME "Creator.MassPin19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=MassPin19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.MassPin19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/MassPin19.input")
		# [r19] (task 5.3 fix 1) a crew cabin's fittings in the Build inspector: calculated, typed and pinned, back to calculated
		add_test(
			NAME "Creator.Fittings19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Fittings19 "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/Fittings19" -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Fittings19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=Fittings19;ORBITER_CREATOR_DIR=TestVessels;ORBITER_VESSEL_PATH=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Fittings19.input")
		# [r19] the fallback on the Kestrel (no free node of the tank's ring size)
		add_test(
			NAME "Creator.Placement19Kestrel"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Kestrel "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/Kestrel" -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Placement19Kestrel PROPERTIES TIMEOUT 300 RESOURCE_LOCK CreatorKestrel
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=Kestrel;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Placement19K.input")
		# [layout19] design 19, 6.1: Build's panels fold (Tab, the strip's button), the view cube snaps the camera,
		# the guide is a one-line strip
		add_test(
			NAME "Creator.Layout19"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Layout19 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Layout19 PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Layout19.input")
		# [layout19] the same at 1280x720 (ORBITER_WINDOW for the run: Orbiter.cfg is not touched): the view keeps
		# 40 % of the width, the slim bar's figures clear of its controls
		add_test(
			NAME "Creator.Layout19Small"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=Layout19S -DWINDOW=1280x720 -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Layout19Small PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "MALLOC_PERTURB_=165;ORBITER_CREATOR_STRICT=1;ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_LAUNCHPAD_BACKDROP=1;ORBITER_LAUNCHPAD_TAB=5;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Layout19Small.input")
		# [flights] the Flights workbench (Src/Orbiter/Creator/FlightsUI.cpp, design 5 M8): two canned flights
		# of the pilot ship (an older and the current version) shown, compared (changed on the ship, both
		# curves, the controls strip, the verdict), the ship put back as in flight 1, a goal added
		find_package(Python3 COMPONENTS Interpreter)
		if (Python3_FOUND)
			add_test(NAME Creator.FlightsFixture COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/Creator/FlightsFixture.py
				${CMAKE_SOURCE_DIR} ${ORBITER_BINARY_ROOT_DIR}/FlightsFixture FlightsDemo)
			set_tests_properties(Creator.FlightsFixture PROPERTIES FIXTURES_SETUP FlightsDemo)
			add_test(
				NAME "Creator.Flights"
				COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
					-DCLASS=FlightsDemo "-DFIXTURE=${ORBITER_BINARY_ROOT_DIR}/FlightsFixture" -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Creator.Flights PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED FlightsDemo
				PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=FlightsDemo;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Flights.input")
			# [impl13] eight hangar <-> flight round trips: no crash (the post-processing descriptor pool
			# made fresh with each session), the Flights list shows each flight on return
			add_test(
				NAME "Creator.RoundTrips"
				COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
					-DCLASS=FlightsDemo "-DFIXTURE=${ORBITER_BINARY_ROOT_DIR}/FlightsFixture" -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Creator.RoundTrips PROPERTIES TIMEOUT 300 FIXTURES_REQUIRED FlightsDemo
				PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=FlightsDemo;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/RoundTrips.input")
		endif()
		# [cockpit] the Cockpit workbench (Src/Orbiter/Creator/CockpitUI.cpp, design 5 M10): a panel added,
		# a dial dragged on and bound to a tank, a switch to the gear; Try it; Save; flown: F8 shows it reading
		add_test(
			NAME "Creator.Cockpit"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=CockpitShip "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/CockpitShip" -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Cockpit PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=CockpitShip;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Cockpit.input")
		# [guided] the Guided level (Src/Orbiter/Creator/GuideUI.cpp, design 5 M11): the guide card at the
		# next step, a check's Fix it doing it, a step skipped, Go to, the guide folded, hidden, shown again
		add_test(
			NAME "Creator.Guided"
			COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
				-DCLASS=GuidedShip "-DFIXTURE=${CMAKE_SOURCE_DIR}/Tests/Creator/GuidedShip" -P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/CreatorTest.cmake
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Creator.Guided PROPERTIES TIMEOUT 300
			PASS_REGULAR_EXPRESSION "CreatorTest: passed" FAIL_REGULAR_EXPRESSION "CreatorTest: failed"
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_DAMAGE=0;ORBITER_NO_SCATTER=1;ORBITER_CREATOR_HANGAR=GuidedShip;ORBITER_CREATOR_DIR=TestVessels;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Creator/Guided.input")
		# [impl17] the creator's UI tests catch a panel reading what its own edit freed (MALLOC_PERTURB_:
		# freed memory overwritten) and a write into a definition replaced earlier in the frame (strict)
		foreach(_t Creator.Hangar Creator.HangarAuto Creator.StagesHangar Creator.NewShip Creator.Build Creator.Staging
				Creator.ShapeEdit Creator.Cockpit Creator.Guided)
			set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "MALLOC_PERTURB_=165" "ORBITER_CREATOR_STRICT=1")
		endforeach()
		if (TEST Creator.Flights)
			set_property(TEST Creator.Flights Creator.RoundTrips APPEND PROPERTY ENVIRONMENT "MALLOC_PERTURB_=165" "ORBITER_CREATOR_STRICT=1")
		endif()
		# [flightlog] the flight log (Src/Orbiter/Creator/FlightLog.h): the stack test rocket
		# flown from the hangar's pad by a test's pilot pressing keys - started over from the
		# test-flight card, then to orbit - its log checked (columns in range, the inputs at
		# the keys' times, the delta-v book within 2 %, events, restart points, goals), then
		# flown on from a restart point (the same masses and speeds); Tests/Creator/FlightLogTest.cmake
		find_package(Python3 COMPONENTS Interpreter)
		if (Python3_FOUND)
			add_test(
				NAME "Creator.FlightLog"
				COMMAND ${CMAKE_COMMAND} "-DEXE=$<TARGET_FILE:${OrbiterTgt}>" "-DROOT=${ORBITER_BINARY_ROOT_DIR}"
					"-DSRC=${CMAKE_SOURCE_DIR}" -DCLASS=FlightLogRocket "-DPYTHON=${Python3_EXECUTABLE}"
					-P ${CMAKE_CURRENT_SOURCE_DIR}/Creator/FlightLogTest.cmake
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Creator.FlightLog PROPERTIES TIMEOUT 4000
				PASS_REGULAR_EXPRESSION "FlightLogTest: passed" FAIL_REGULAR_EXPRESSION "FlightLogTest: failed"
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_NO_SCATTER=1;ORBITER_DAMAGE=0")
		endif()

		# Sound in the instant replay (Tests/Audio/Replay.input): a burn heard
		# from the cockpit, and again when the replay plays it
		if (Python3_FOUND)
			add_test(
				NAME "Audio.Replay"
				COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Input/Orbit.scn" "--fixedstep=0.02"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Audio.Replay PROPERTIES TIMEOUT 120 FIXTURES_SETUP AudioReplay
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY=0;ORBITER_MFD_WINDOWS=0;ORBITER_KEYS=Orbiter;ORBITER_VK_TEST_INPUT=${CMAKE_SOURCE_DIR}/Tests/Audio/Replay.input;ORBITER_AUDIO_RENDER=${ORBITER_BINARY_ROOT_DIR}/Audio.Replay.wav;ORBITER_AUDIO_AMBIENCE=0;ORBITER_AUDIO_RADIO=0;ORBITER_AUDIO_CALLOUTS=0")
			add_test(
				NAME "Audio.ReplayCheck"
				COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_SOURCE_DIR}/Tests/Audio/analyze.py "${ORBITER_BINARY_ROOT_DIR}/Audio.Replay.wav"
					--level 0.3:0.9:all:-inf:-90 --level 1.5:3.5:all:-50:-5 --level 9.0:9.9:all:-inf:-60 --level 11.5:13.5:all:-50:-5 --level 16:17.5:all:-inf:-60
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Audio.ReplayCheck PROPERTIES TIMEOUT 60 FIXTURES_REQUIRED AudioReplay)
		endif()

		# Remote control for playtesting (OVP/VulkanClient/RemoteControl.h,
		# Utils/Playtest/orbctl.py): a session driven over its socket
		find_package(Python3 COMPONENTS Interpreter)
		if (Python3_FOUND)
			add_test(
				NAME "Playtest.Remote"
				COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/Tests/Playtest/remote_test.py
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Playtest.Remote PROPERTIES TIMEOUT 300
				ENVIRONMENT "ORBITER_VK_SKY=0;ORBITER_BUILD=${ORBITER_BINARY_ROOT_DIR}")
		endif()

		# The simulated sky (needs its data, Config/CSphere/Sky, else left
		# out): the bake's brightness in some directions against reference
		# values (Tests/Sky/reference.txt), the zodiacal light against the
		# measured
		if (EXISTS "${ORBITER_BINARY_ROOT_DIR}/Config/CSphere/Sky/stars.bin")
			add_test(
				NAME "Sky.Check"
				COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Sky/Sky.scn" "--maxframes=5"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Sky.Check PROPERTIES TIMEOUT 120
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_SKY_CACHE=0;ORBITER_VK_SKY_CHECK=${CMAKE_SOURCE_DIR}/Tests/Sky/reference.txt"
				PASS_REGULAR_EXPRESSION "sky check: [0-9]+ of [0-9]+ passed"
				FAIL_REGULAR_EXPRESSION "FAILED")
			# The camera exposure (docs/superpowers/plans/2026-12-16-vk-camera-exposure.md):
			# the 14 reference scenes' metered EV100 against the approved camera's
			# (Tests/Exposure/expected.csv, +-0.5 EV), the still ones steady
			if (Python3_FOUND)
				add_test(
					NAME "Vulkan.ExposureCheck"
					COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/Tests/Exposure/run.py check
						--build ${ORBITER_BINARY_ROOT_DIR} --out ${CMAKE_CURRENT_BINARY_DIR}/Exposure
					WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
				)
				set_tests_properties(Vulkan.ExposureCheck PROPERTIES TIMEOUT 1500
					PASS_REGULAR_EXPRESSION "ExposureCheck: passed"
					FAIL_REGULAR_EXPRESSION "ExposureCheck: failed")
				# the camera turned, zoomed, into the night, a take-off: the exposure steady
				add_test(
					NAME "Vulkan.ExposureMotion"
					COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/Tests/Exposure/run.py motion
						--build ${ORBITER_BINARY_ROOT_DIR} --out ${CMAKE_CURRENT_BINARY_DIR}/ExposureMotion
					WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
				)
				set_tests_properties(Vulkan.ExposureMotion PROPERTIES TIMEOUT 900
					PASS_REGULAR_EXPRESSION "ExposureMotion: passed"
					FAIL_REGULAR_EXPRESSION "ExposureMotion: failed")
			endif()
		endif()
		# the sky through a black hole: the client's ray tracer against the
		# core's Kerr geodesics
		add_test(
			NAME "Lens.Check"
			COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Lens/Lens.scn" "--maxframes=40"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Lens.Check PROPERTIES TIMEOUT 120
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_LENS_CHECK=30;ORBITER_VK_SKY_OBSERVER=10,0,0"
			PASS_REGULAR_EXPRESSION "lens check at r = [0-9.]+ M: .* ok"
			FAIL_REGULAR_EXPRESSION "FAILED")
		# the stars binned for that sky, and for a warp field's: again and again alike
		add_test(
			NAME "Lens.StarBins"
			COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Lens/Lens.scn" "--maxframes=40"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Lens.StarBins PROPERTIES TIMEOUT 120
			ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_LENS_CHECK=30;ORBITER_VK_SKY_OBSERVER=10,0,0"
			PASS_REGULAR_EXPRESSION "star bins check: .* ok"
			FAIL_REGULAR_EXPRESSION "FAILED")
		# a settings file from when the warp field had strengths
		foreach(strength Off Subtle Medium Strong)
			set(warp_cfg "${CMAKE_BINARY_DIR}/Testing/WarpField${strength}.cfg")
			file(WRITE "${warp_cfg}" "WarpField = ${strength}\n")
			set(warp_shown "on")
			if (strength STREQUAL "Off")
				set(warp_shown "off")
			endif()
			add_test(
				NAME "Graphics.WarpField${strength}"
				COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Lens/Lens.scn" "--maxframes=2"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set_tests_properties(Graphics.WarpField${strength} PROPERTIES TIMEOUT 120
				ENVIRONMENT "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_GRAPHICS_CFG=${warp_cfg}"
				PASS_REGULAR_EXPRESSION "graphics settings: warp field ${warp_shown}")
		endforeach()
		# Aerodynamics from shape against the stock vessels' (an evaluation:
		# polars and flights in its log; fails only if it breaks)
		add_test(
			NAME "Aero.AutoEval"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Aero/AutoEval.scn" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		set_tests_properties(Aero.AutoEval PROPERTIES TIMEOUT 300)
		# Nyx's donor star where the scene draws it (light-time, aberration)
		# and where the lens trace sees it: at rest relative to the hole, and
		# moving with the star (0.07 c: the relativistic view)
		foreach(mode Rest Comoving)
			add_test(
				NAME "Lens.Donor${mode}"
				COMMAND ${ORBITER_TEST_EXE} -p VulkanClient "--scenariox=${CMAKE_SOURCE_DIR}/Tests/Lens/Donor.scn" "--maxframes=40"
				WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
			)
			set(donor_env "ORBITER_VK_OFFSCREEN=1;ORBITER_VK_LENS_DONOR_CHECK=30")
			if (mode STREQUAL "Comoving")
				list(APPEND donor_env "DONOR_COMOVE=1")
			endif()
			set_tests_properties(Lens.Donor${mode} PROPERTIES TIMEOUT 120
				ENVIRONMENT "${donor_env}"
				PASS_REGULAR_EXPRESSION "donor check at [0-9.]+ M: .* ok"
				FAIL_REGULAR_EXPRESSION "FAILED")
		endforeach()
	endif()

endif()

# The damage model (Damage.<scenario>): what flies, lands, docks and crashes
# with damage off must do the same, or what a test expects of it with damage
# on (its script asks get_damagemodel), with the damage model on: each scenario
# test that does not set ORBITER_DAMAGE itself runs again with it on. (Not the
# long transfer flights: hours of coasting and a few burns, minutes each.)
if (ORBITER_TEST_EXE)
	set(_damage_skip TransferFlightTest TransferMarsFlightTest RouteFlightTest)
	foreach(Scenario ${TestScenarios})
		get_filename_component(test_name ${Scenario} NAME_WE)
		get_test_property(Scenario.${test_name} ENVIRONMENT _env)
		if (NOT _env)
			set(_env "")
		endif()
		if (_env MATCHES "ORBITER_DAMAGE=" OR test_name IN_LIST _damage_skip)
			continue()
		endif()
		add_test(
			NAME "Damage.${test_name}"
			COMMAND ${ORBITER_TEST_EXE} "--scenariox=${Scenario}" "--fixedstep=0.02"
			WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
		)
		get_test_property(Scenario.${test_name} TIMEOUT _timeout)
		set_tests_properties(Damage.${test_name} PROPERTIES TIMEOUT ${_timeout})
		if (_env)
			set_property(TEST Damage.${test_name} PROPERTY ENVIRONMENT "${_env}")
		endif()
		set_property(TEST Damage.${test_name} APPEND PROPERTY ENVIRONMENT "ORBITER_DAMAGE=1")
		get_test_property(Scenario.${test_name} FIXTURES_REQUIRED _fixtures) # (a kit ship's generated meshes)
		if (_fixtures)
			set_property(TEST Damage.${test_name} PROPERTY FIXTURES_REQUIRED "${_fixtures}")
		endif()
	endforeach()
	# (its DG on the Moon loses its nose against the boulder and rests there,
	# damaged: hull-vertex ground contacts and its piece settling against it
	# make each step slow - some 130 s for its 45 s)
	if (TEST Damage.ScatterCollisionTest)
		set_tests_properties(Damage.ScatterCollisionTest PROPERTIES TIMEOUT 300)
	endif()
	if (TEST Damage.DGVFlightTest) # (56 s on an idle machine)
		set_tests_properties(Damage.DGVFlightTest PROPERTIES TIMEOUT 150)
	endif()
endif()

# Every test runs with the damage model as it says, never as the build's
# Orbiter.cfg happens to have it (DamageModel, the Launchpad's option): off
# where it does not say
get_property(_orbiter_tests DIRECTORY PROPERTY TESTS)
foreach(_t ${_orbiter_tests})
	get_test_property(${_t} ENVIRONMENT _env)
	if (NOT _env MATCHES "ORBITER_DAMAGE=")
		set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "ORBITER_DAMAGE=0")
	endif()
endforeach()

# Every test that runs Orbiter: a log of its own and no saves at its end (ORBITER_LOG, ORBITER_NO_SAVE):
# tests run side by side in one folder, and Orbiter.log, the config and "(Current state)" are shared
file(MAKE_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}/Testing/logs)
get_property(_orbiter_tests DIRECTORY PROPERTY TESTS)
foreach(_t ${_orbiter_tests})
	set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "ORBITER_LOG=${ORBITER_BINARY_ROOT_DIR}/Testing/logs/${_t}.log" "ORBITER_NO_SAVE=1")
endforeach()

# [kit] The stock parts kit (Parts/Stock, Meshes/Kit/Stock, Textures/Kit/Stock):
# the validator's checks that need no Blender (Utils/PartKit/part_check.py:
# joint rings, hulls, budgets, textures and their maps, element points, sane
# numbers, credits), and the pilot ship's definition against the part files.
# They need Python 3 with numpy (skipped without).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
	add_test(NAME Kit.PartCheck COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/Utils/PartKit/part_check.py all
		WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
	set_tests_properties(Kit.PartCheck PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
	add_test(NAME Kit.PilotDef COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/Utils/PartKit/pilotdef.py --check
		WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
	set_tests_properties(Kit.PilotDef PROPERTIES TIMEOUT 60)
	# [shapes] every shape starter held to the kit validator's mesh checks (Utils/PartKit/shape_check.py)
	add_test(NAME Shapes.Check COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/Utils/PartKit/shape_check.py $<TARGET_FILE:ShapeGenTool>
		WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
	set_tests_properties(Shapes.Check PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77)
endif()

# Every test: the tests' own vessel definitions (copied here, or written by
# their scripts) are in TestVessels/, which only the tests read
# (ORBITER_VESSEL_PATH): the build's Vessels/ holds the real ships alone;
# test-only class cfgs likewise in TestConfig/Vessels (ORBITER_CONFIG_PATH)
get_property(_orbiter_tests DIRECTORY PROPERTY TESTS)
foreach(_t ${_orbiter_tests})
	set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "ORBITER_VESSEL_PATH=TestVessels")
	set_property(TEST ${_t} APPEND PROPERTY ENVIRONMENT "ORBITER_CONFIG_PATH=TestConfig")
endforeach()
