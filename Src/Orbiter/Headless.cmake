# Copyright (c) Martin Schweiger
# Licensed under the MIT License

# Headless Orbiter executable for non-Windows platforms.
# Builds the simulation core without graphics client, launchpad, Win32
# dialogs or DirectInput. Platform-specific replacements live in Src/Platform.

FetchContent_MakeAvailable(imgui)
FetchContent_MakeAvailable(implot)
find_package(Threads REQUIRED)

set(PLATFORM_DIR ${CMAKE_SOURCE_DIR}/Src/Platform)

set(headless_src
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
# Dialogs (ImGui based)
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
	Select.cpp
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
# Utils
	D3dmath.cpp
	Log.cpp
	Memstat.cpp
	Util.cpp
	ZTreeMgr.cpp
# Sound
	Audio/Ambience.cpp
	Audio/AmbienceSynth.cpp
	Audio/MusicSynth.cpp
	Audio/Hrtf.cpp
	Audio/Loudness.cpp
	Audio/Assets.cpp
	Audio/OrbiterScene.cpp
	Audio/FlightState.cpp
	Audio/FlightSampler.cpp
	Audio/CrewLines.cpp
	Audio/DebugEnv.cpp
	Audio/ClipSynth.cpp
	Audio/Music.cpp
	Audio/AudioEngine.cpp
	Audio/AudioSystem.cpp
	Audio/BlastSynth.cpp
	Audio/BoomSynth.cpp
	Audio/Callouts.cpp
	Audio/Contacts.cpp
	Audio/ContactVoices.cpp
	Audio/SampleBank.cpp
	Audio/CreakSynth.cpp
	Audio/Ears.cpp
	Audio/Effects.cpp
	Audio/FireSynth.cpp
	Audio/Medium.cpp
	Audio/Miniaudio.cpp
	Audio/PathNode.cpp
	Audio/Radio.cpp
	Audio/WarpDrive.cpp
	Audio/RadioSynth.cpp
	Audio/RcsSynth.cpp
	Audio/SplashSynth.cpp
	Audio/RocketSynth.cpp
	Audio/Synth.cpp
	Audio/ThunderSynth.cpp
	Audio/Track.cpp
	Audio/VesselSounds.cpp
	Audio/WavWriter.cpp
	Audio/WindSynth.cpp
	Audio/World.cpp
	Audio/XrConfig.cpp
	Audio/XRSoundShim.cpp
# Platform layer
	${PLATFORM_DIR}/posix/InputPosix.cpp
	${PLATFORM_DIR}/posix/LaunchpadPosix.cpp
	${PLATFORM_DIR}/posix/OrbiterPosix.cpp
	${PLATFORM_DIR}/posix/PosixPlatform.cpp
	${PLATFORM_DIR}/posix/ScenarioBuilder.cpp
	${PLATFORM_DIR}/posix/WorldsPage.cpp
	${PLATFORM_DIR}/posix/WorldsWindow.cpp
	${PLATFORM_DIR}/posix/MissionsWindow.cpp
	${PLATFORM_DIR}/posix/WorldShell.cpp
	${PLATFORM_DIR}/posix/WorldShellEdit.cpp
	${PLATFORM_DIR}/posix/WorldShellTime.cpp
	${PLATFORM_DIR}/posix/PlayerRun.cpp
)

# [creator] Creator mode (the vessel editor, Creator/; its launchpad page): a list of its own, for merging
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
	${PLATFORM_DIR}/posix/CreatorPage.cpp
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
list(APPEND headless_src ${creator_src})

# The simulation core is a shared library, so that plugin modules and tests
# can link against the Orbiter API (on Windows, they link Orbiter.exe's
# import library instead).
add_library(OrbiterCore SHARED ${headless_src})

target_include_directories(OrbiterCore PUBLIC
	${PLATFORM_DIR}/posix/include
	${PLATFORM_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_SOURCE_DIR}/Orbitersdk/include
	${CMAKE_SOURCE_DIR}/OVP
	${CMAKE_SOURCE_DIR}/Extern/miniaudio
	${ORBITER_BINARY_SDK_DIR}/XRSound
	${CMAKE_CURRENT_BINARY_DIR}
	${TRACY_CLIENT_INCLUDE}
	${imgui_SOURCE_DIR}
	${implot_SOURCE_DIR}
)

target_compile_definitions(OrbiterCore PRIVATE NOGRAPHICS)

target_link_libraries(OrbiterCore
	PRIVATE
	OrbiterControls
	Orbitersdk
	lua::lib
	zlib
	${CMAKE_DL_LIBS}
	Threads::Threads
	${TRACY_CLIENT}
)

set_target_properties(OrbiterCore PROPERTIES
	LIBRARY_OUTPUT_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	INSTALL_RPATH "$ORIGIN"
	ORBITER_NOT_A_MODULE ON
	FOLDER Core
)

add_executable(Orbiter ${PLATFORM_DIR}/posix/OrbiterMain.cpp)

target_link_libraries(Orbiter OrbiterCore)

set_target_properties(Orbiter PROPERTIES
	INSTALL_RPATH "$ORIGIN"
	RUNTIME_OUTPUT_DIRECTORY ${ORBITER_BINARY_ROOT_DIR}
	OUTPUT_NAME Orbiter
	FOLDER Core
)

install(TARGETS Orbiter OrbiterCore
	RUNTIME DESTINATION ${ORBITER_INSTALL_ROOT_DIR}
	LIBRARY DESTINATION ${ORBITER_INSTALL_ROOT_DIR}
)

string(TIMESTAMP DATE "%d %b %Y")
string(TIMESTAMP VERSION "%y%m%d")
configure_file(about.hpp.in about.hpp @ONLY)

# The vessel definition sources (and only they, and the scenario builder that reads them) include the vendored JSON parser
set_source_files_properties(VesselDef.cpp ControlsHost.cpp VesselClasses.cpp VesselDefExpr.cpp VesselDefExport.cpp VesselDefAero.cpp GenericVessel.cpp GenericParts.cpp GenericBehaviour.cpp
	${PLATFORM_DIR}/posix/ScenarioBuilder.cpp
	VesselDefLogic.cpp GenericVesselLogic.cpp VesselDefFx.cpp VesselFx.cpp VesselDefStack.cpp VesselStack.cpp
	VesselDefCockpit.cpp GenericPanel.cpp # [panels]
	PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
# [creator] (the editor works on vessel definitions)
set_source_files_properties(${creator_src}
	PROPERTIES INCLUDE_DIRECTORIES ${CMAKE_SOURCE_DIR}/Extern/nlohmann_json)
