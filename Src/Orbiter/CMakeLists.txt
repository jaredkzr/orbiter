# Copyright (c) Martin Schweiger
# Licensed under the MIT License

if(ORBITER_HEADLESS)
	include(Headless.cmake)
	return()
endif()

# SAFESEH linker flag must be turned off because the DX7 libraries don't support it'
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -SAFESEH:NO")
FetchContent_MakeAvailable(imgui)
FetchContent_MakeAvailable(implot)

# Sources for all Orbiter executable targets
set(common_src
# General source files
	Astro.cpp
	Camera.cpp
	CamRig.cpp
	HeadSpring.cpp
	Rumble.cpp
	VesselRumble.cpp
	cmdline.cpp
	Config.cpp
	console_ng.cpp
	Element.cpp
	elevmgr.cpp
	Help.cpp
	Input.cpp
	Keymap.cpp
	ControlsHost.cpp
	ControlsUI.cpp
	LightEmitter.cpp
	Mesh.cpp
	Nav.cpp
	Orbiter.cpp
	PlaybackEd.cpp
	Psys.cpp
	Script.cpp
	Shadow.cpp
	State.cpp
	Vecmat.cpp
	VectorMap.cpp
    ConsoleManager.cpp
	TimeData.cpp
# Launchpad
	Launchpad.cpp
	LpadTab.cpp
	TabAbout.cpp
	TabExtra.cpp
	TabModule.cpp
	TabOptions.cpp
	TabScenario.cpp
	TabVideo.cpp
# Dialogs
	CustomControls.cpp
	DialogWin.cpp
	DlgCamera.cpp
	DlgCapture.cpp
	DlgFocus.cpp
	DlgFunction.cpp
	DlgHelp.cpp
	DlgInfo.cpp
	DlgMap.cpp
	DlgMgr.cpp
	DlgFlightMenu.cpp
	DlgKeyHelp.cpp
	DlgOptions.cpp
	DlgRecorder.cpp
	DlgTacc.cpp
	htmlctrl.c
	Select.cpp
	OptionsPages.cpp
# Body classes
	Body.cpp
	BodyIntegrator.cpp
	PinesGrav.cpp
	Celbody.cpp
	Planet.cpp
	GasGiant.cpp
	Rigidbody.cpp
	Star.cpp
	BlackHole.cpp
# Vessel classes
	FlightRecorder.cpp
	StackBreak.cpp
	SuperVessel.cpp
	ContactSolver.cpp
	CollisionHull.cpp
	ConvexGeometry.cpp
	BaseDoc.cpp
	BaseText.cpp
	BaseKit.cpp
	GroundClearing.cpp
	Builder.cpp
	Launch.cpp
	LaunchSpawn.cpp
	ShipEdit.cpp
	VesselClasses.cpp
	DlgLaunch.cpp
	BaseEdit.cpp
	WorldBases.cpp
	WorldStore.cpp
	WorldStart.cpp
	ShipList.cpp
	ShipListLoad.cpp
	ShipDefs.cpp
	WorldSession.cpp
	ConvexDecomposition.cpp
	VesselCollision.cpp
	Structure.cpp
	HeatPoints.cpp
	Debris.cpp
	PiecePrep.cpp
	GroundCull.cpp
	Parallel.cpp
	Maneuver.cpp
	Trajectory.cpp
	Transfer.cpp
	Conics.cpp
	RelTravel.cpp
	WarpFlight.cpp
	WarpView.cpp
	WarpPath.cpp
	WorldCard.cpp
	RelFlight.cpp
	StarClass.cpp
	StarTargets.cpp
	Relativity.cpp
	Kerr.cpp
	Routes.cpp
	MapView.cpp
	BuilderView.cpp
	UiAnchor.cpp
	UiTheme.cpp
	SettingsUI.cpp
	TerrainDetail.cpp
	PlayaMap.cpp
	ProcTerrain.cpp
	GroundScatter.cpp
	Cities.cpp
	CityOsm.cpp
	GroundFilter.cpp
	Sea.cpp
	SeaSwell.cpp
	SeaShelter.cpp
	HullWater.cpp
	Hydro.cpp
	Replay.cpp
	VesselManeuver.cpp
	Vessel.cpp
	VesselAero.cpp
	AirfoilModel.cpp
	AutoAero.cpp
	VesselWater.cpp
	MeshTransform.cpp
	VesselIntrospect.cpp
	VesselDef.cpp
	VesselDefExpr.cpp
	VesselDefExport.cpp
	VesselDefAero.cpp
	GenericVessel.cpp
	GenericParts.cpp
	GenericBehaviour.cpp
	GenericVesselLogic.cpp
	VesselDefLogic.cpp
	VesselDefFx.cpp
	VesselFx.cpp
	VesselDefStack.cpp # [stacks]
	StandHold.cpp # [stages] (a ship held on a launch stand)
	VesselStack.cpp # [stacks]
	VesselDefCockpit.cpp # [panels]
	GenericPanel.cpp # [panels]
	Vesselbase.cpp
	Vesselstatus.cpp
# Surface base classes
	Base.cpp
	Baseobj.cpp
# Cockpit classes
	Defpanel.cpp
	hud.cpp
	MenuInfoBar.cpp
	Pane.cpp
	Panel.cpp
	Panel2D.cpp
	VCockpit.cpp
# MFD classes
	Mfd.cpp
	MfdAlign.cpp
	MfdComms.cpp
	MfdDocking.cpp
	MfdHsi.cpp
	MfdLanding.cpp
	MfdMap.cpp
	MfdMap_old.cpp
	MfdOrbit.cpp
	MfdSurface.cpp
	MfdSync.cpp
	MfdTransfer.cpp
	MfdRelTravel.cpp
	MfdPlanner.cpp
	MfdUI.cpp
	MfdWindow.cpp
	MfdUser.cpp
# API implementations
	CamAPI.cpp
	CelSphereAPI.cpp
	DrawAPI.cpp
	GraphicsAPI.cpp
	MFDAPI.cpp
	ModuleAPI.cpp
	OrbiterAPI.cpp
# Graphics utils
	D3d7util.cpp
	D3dmath.cpp
	Di7frame.cpp
# Utils
	Log.cpp
	Memstat.cpp
	Util.cpp
	ZTreeMgr.cpp
# Resources
	Orbiter.rc
	Orbiter.ico
	${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
)

# [creator] Creator mode (the vessel editor, Creator/): a list of its own, for merging
set(creator_src
	Creator/Model.cpp
	Creator/Viewport.cpp
	Creator/HangarSession.cpp
	Creator/HangarUI.cpp
	Creator/HangarView.cpp
	Creator/Inspector.cpp
	# [flightlog] the flight log, the goals, the test-flight card
	Creator/FlightLog.cpp
	Creator/FlightFolder.cpp
	Creator/FlightGoals.cpp
	Creator/FlightCard.cpp
)
# [stages] the Stages workbench and the rail (design 5, M6)
list(APPEND creator_src
	Creator/StageModel.cpp
	Creator/StagesSession.cpp
	Creator/StagesUI.cpp
)
# [catalogue] the kit catalogue and kit model (design 5, M2b)
list(APPEND creator_src
	Creator/KitCatalogue.cpp
	Creator/KitModel.cpp
	Creator/Tech.cpp # [r19]
	Creator/Calc.cpp # [r19]
	Creator/KitSession.cpp
	# [build] the Build workbench (design 5, M3)
	Creator/Build.cpp
	Creator/BuildUI.cpp
	Creator/ViewCube.cpp
	Creator/Gizmo.cpp # [gizmo19]
	Creator/GizmoDraw.cpp # [basebuilder] (gizmo::Draw, from HangarView.cpp)
	Creator/BuildGizmo.cpp # [gizmo19]
	Creator/KitMove.cpp # [gizmo19]
)
# [shapes] the shape generators (design 5, M4a) and the kit model's shapes
list(APPEND creator_src
	ShapeGen.cpp
	Creator/KitShapes.cpp
	# [shape-edit] shape editing and "From the parts" aerodynamics (design 5, M4b)
	Creator/PartsAero.cpp
	Creator/PartsBalance.cpp
	Creator/ShapeEdit.cpp
	Creator/ShapeEditUI.cpp
	Creator/ShapePanes.cpp # [panes19]
	Creator/ShapePanesLoft.cpp # [shapeops19]
	Creator/ShapePanesKinds.cpp # [4.3]
	Creator/RefImages.cpp # [refimg19]
	Creator/ShapeOps.cpp # [shapeops19]
	# [flights] the Flights workbench (design 5, M8)
	Creator/FlightsModel.cpp
	Creator/FlightsUI.cpp
	# [cockpit] the Cockpit workbench (design 5, M10)
	Creator/CockpitModel.cpp
	Creator/CockpitUI.cpp
	# [guided] the Guided level: the guide, plain words (design 5, M11)
	Creator/GuideModel.cpp
	Creator/GuideUI.cpp
	Creator/PlainWords.cpp
)
list(APPEND common_src ${creator_src})

set(Orbiter_includes
	${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_SOURCE_DIR}/Src/Platform
	${CMAKE_SOURCE_DIR}/Orbitersdk/include
	${CMAKE_SOURCE_DIR}/OVP
	${CMAKE_CURRENT_BINARY_DIR}
	${HTMLHELP_INCLUDE_DIR}
)

set(Orbiter_common_libs
	OrbiterControls
	Winmm.dll
	comctl32.lib
	UxTheme.lib
	version.lib
	${HTML_HELP_LIBRARY}
	zlib
	lua::lib # (vessel definitions' logic scripts: GenericVesselLogic.cpp)
	${HTMLHELP_LIB}
	$<TARGET_FILE:Orbitersdk>
	$<TARGET_FILE:DlgCtrl>
)
set(Orbiter_libs
	dxguid.lib
	dinput8.lib
)

set(Orbiter_depends
	Orbitersdk
	DlgCtrl
)

# Orbiter executable (graphics server version)
add_executable(Orbiter ${common_src})

set_target_properties(Orbiter
	PROPERTIES
	LINK_FLAGS "/SUBSYSTEM:CONSOLE /ENTRY:WinMainCRTStartup"
	RUNTIME_OUTPUT_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	OUTPUT_NAME Orbiter
	VS_DEBUGGER_WORKING_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	COMPILE_DEFINITIONS "NOGRAPHICS;DIRECTINPUT_VERSION=0x0800"
	FOLDER Core
)

target_include_directories(Orbiter PUBLIC ${Orbiter_includes} ${TRACY_CLIENT_INCLUDE} ${imgui_SOURCE_DIR}/ ${imgui_SOURCE_DIR}/backends ${implot_SOURCE_DIR}/)

target_link_libraries(Orbiter ${Orbiter_common_libs} ${Orbiter_libs} ${TRACY_CLIENT})

add_dependencies(Orbiter ${Orbiter_depends})

# Installation: Orbiter executable (graphics-server versions)
install(TARGETS Orbiter	RUNTIME DESTINATION ${ORBITER_INSTALL_ROOT_DIR})

# If the standard Orbiter executable is not built...
set_target_properties(Orbiter PROPERTIES ENABLE_EXPORTS 1)

# ...we have to use the NG version to export the API links
install(FILES $<TARGET_LINKER_FILE:Orbiter>	DESTINATION ${ORBITER_INSTALL_SDK_DIR}/lib)

# Copy library to its Orbitersdk/lib location so that external project integrated into the build can find it
add_custom_command(TARGET ${OrbiterTgt}	POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E make_directory ${ORBITER_BINARY_SDK_DIR}/lib
	COMMAND ${CMAKE_COMMAND} -E copy ${ORBITER_LIB} ${ORBITER_BINARY_SDK_DIR}/lib/ 
)

string(TIMESTAMP DATE "%d %b %Y")
string(TIMESTAMP VERSION "%y%m%d")
configure_file(about.hpp.in about.hpp @ONLY)

# The vessel definition sources (and only they) include the vendored JSON parser
set_source_files_properties(VesselDef.cpp ControlsHost.cpp VesselClasses.cpp VesselDefExpr.cpp VesselDefExport.cpp VesselDefAero.cpp GenericVessel.cpp GenericParts.cpp GenericBehaviour.cpp
	VesselDefLogic.cpp GenericVesselLogic.cpp VesselDefFx.cpp VesselFx.cpp VesselDefStack.cpp VesselStack.cpp
	VesselDefCockpit.cpp GenericPanel.cpp # [panels]
	PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
# [creator] (the editor works on vessel definitions)
set_source_files_properties(${creator_src}
	PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
