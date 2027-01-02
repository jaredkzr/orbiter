# Copyright (c) Martin Schweiger
# Licensed under the MIT License

# Vulkan graphics client (cross-platform, SDL3 windowing and input)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${ORBITER_BINARY_PLUGIN_DIR})

find_package(Vulkan REQUIRED)

# SDL3: use the system package if available, otherwise fetch it
find_package(SDL3 CONFIG QUIET)
if(NOT SDL3_FOUND)
	include(FetchContent)
	FetchContent_Declare(SDL3
		GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
		GIT_TAG release-3.2.10
	)
	set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
	FetchContent_MakeAvailable(SDL3)
endif()

# Vulkan Memory Allocator (header-only)
include(FetchContent)
# stb_image (public domain / MIT): JPEG images (scenario previews)
FetchContent_Declare(stb
	GIT_REPOSITORY https://github.com/nothings/stb.git
	GIT_TAG 31c1ad37456438565541f4919958214b6e762fb4
)
FetchContent_GetProperties(stb)
if(NOT stb_POPULATED)
	FetchContent_Populate(stb)
endif()

FetchContent_Declare(VulkanMemoryAllocator
	GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
	GIT_TAG v3.2.1
)
FetchContent_GetProperties(VulkanMemoryAllocator)
if(NOT vulkanmemoryallocator_POPULATED)
	FetchContent_Populate(VulkanMemoryAllocator)
endif()

FetchContent_MakeAvailable(imgui)
FetchContent_MakeAvailable(implot)

# --------------------------------------------------------------------------
# Shaders: GLSL -> SPIR-V, embedded into the module

find_program(GLSLANG_VALIDATOR NAMES glslangValidator glslang)
if(GLSLANG_VALIDATOR)
	set(GLSLANG_CMD ${GLSLANG_VALIDATOR})
else()
	message(STATUS "glslangValidator not found: building glslang from source")
	FetchContent_Declare(glslang
		GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
		GIT_TAG 15.1.0
	)
	set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
	set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
	set(GLSLANG_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
	set(ENABLE_GLSLANG_BINARIES ON CACHE BOOL "" FORCE)
	FetchContent_MakeAvailable(glslang)
	set(GLSLANG_CMD $<TARGET_FILE:glslang-standalone>)
	set(GLSLANG_DEP glslang-standalone)
endif()

set(SHADER_SRC
	Shaders/mesh.vert
	Shaders/mesh.frag
	Shaders/draw2d.vert
	Shaders/draw2d.frag
	Shaders/draw2d_lit.frag
	Shaders/particle.vert
	Shaders/particle.frag
	Shaders/tile.vert
	Shaders/tile.frag
	Shaders/sky.vert
	Shaders/sky.frag
	Shaders/shadow.vert
	Shaders/shadow_alpha.vert
	Shaders/shadow_alpha.frag
	Shaders/shadow_inst.vert
	Shaders/tile_mesh.comp
	Shaders/light_tiles.comp
	Shaders/sky_lut.comp
	Shaders/shadow_impostor_inst.vert
	Shaders/mesh_inst.vert
	Shaders/prepass_inst.vert
	Shaders/impostor_inst.vert
	Shaders/prepass_impostor_inst.vert
	Shaders/building.vert
	Shaders/building.frag
	Shaders/prepass_building.vert
	Shaders/cityfar.vert
	Shaders/cityfar.frag
	Shaders/prepass_cityfar.vert
	Shaders/prepass_cityfar.frag
	Shaders/shadow_building.vert
	Shaders/lamp.vert
	Shaders/lamp.frag
	Shaders/post.vert
	Shaders/bloom_down.frag
	Shaders/bloom_up.frag
	Shaders/tonemap.frag
	Shaders/viewcam.frag
	Shaders/viewcam_meter.comp
	Shaders/doppler.frag
	Shaders/histogram.comp
	Shaders/adapt.comp
	Shaders/localgrid.comp
	Shaders/prepass.vert
	Shaders/prepass.frag
	Shaders/ao.comp
	Shaders/aoblur.comp
	Shaders/taa.comp
	Shaders/taa32.comp
	Shaders/atm_transmittance.comp
	Shaders/atm_multiscat.comp
	Shaders/cloudnoise.comp
	Shaders/cloudmap.vert
	Shaders/cloudmap.frag
	Shaders/clouds.comp
	Shaders/cloudweather.comp
	Shaders/cloudcomp.frag
	Shaders/envfilter.comp
	Shaders/envfilter32.comp
	Shaders/prepass_tile.frag
	Shaders/prepass_tile.vert
	Shaders/ssr_hiz.comp
	Shaders/ssr_trace.comp
	Shaders/ssr_trace_rt.comp
	Shaders/rtlight_trace.comp
	Shaders/room_trace.comp
	Shaders/rtlight_temporal.comp
	Shaders/rtlight_filter.comp
	Shaders/ssr_resolve.comp
	Shaders/ssr_temporal.comp
	Shaders/plume.vert
	Shaders/plume.frag
	Shaders/plasma.vert
	Shaders/plasma.frag
	Shaders/plasma_flow.vert
	Shaders/plasma_flow.frag
	Shaders/plasma_jfa.comp
	Shaders/plasma_vol.vert
	Shaders/plasma_vol.frag
	Shaders/plasma_trail.vert
	Shaders/plasma_trail.frag
	Shaders/reentry_trail.vert
	Shaders/reentry_trail.frag
	Shaders/reentry_trail_under.frag
	Shaders/plume_comp.frag
	Shaders/fireball_grid.comp
	Shaders/fireball_sun.comp
	Shaders/fireball.vert
	Shaders/fireball.frag
	Shaders/fireball_comp.frag
	Shaders/crashcolumn.comp
	Shaders/crashcolumn_sun.comp
	Shaders/crashcolumn.frag
	Shaders/shimmer.frag
	Shaders/shock_env.comp
	Shaders/shock.frag
	Shaders/shock_vapour.frag
	Shaders/warp_table.comp
	Shaders/warp_stars.comp
	Shaders/warp_lens.vert
	Shaders/warp_lens.frag
	Shaders/warp_star.vert
	Shaders/warp_star.frag
	Shaders/scorch.vert
	Shaders/scorch.frag
	Shaders/particle_emit.comp
	Shaders/particle_update.comp
	Shaders/particle_update_rt.comp
	Shaders/particle_light.comp
	Shaders/particle_light_rt.comp
	Shaders/particle_shadow_splat.comp
	Shaders/particle_shadow_sum.comp
	Shaders/flame_splat.comp
	Shaders/flame_trans.comp
	Shaders/particle_sortkeys.comp
	Shaders/particle_sort.comp
	Shaders/particle_sort_local.comp
	Shaders/particle_batches.comp
	Shaders/smoke_splat.comp
	Shaders/smoke_resolve.comp
	Shaders/smoke_march.frag
	Shaders/smoke_march.comp
	Shaders/smoke_thick.frag
	Shaders/smoke_blur.comp
	Shaders/smoke_screen.frag
	Shaders/gpuparticle.vert
	Shaders/gpuparticle.frag
	Shaders/sprite_depth.frag
	Shaders/sprite_full.frag
	Shaders/ring.vert
	Shaders/ring.frag
	Shaders/ringshadow.frag
	Shaders/displaymask.frag
	Shaders/ggclouds.comp
	Shaders/sky_bake.comp
	Shaders/milkyway.vert
	Shaders/milkyway.frag
	Shaders/cosmicbg.frag
	Shaders/star.frag
	Shaders/starglow.vert
	Shaders/starglow.frag
	Shaders/lens_trace.comp
	Shaders/lens_stars.comp
	Shaders/lenssky.frag
	Shaders/star_select.comp
	Shaders/star_gen.comp
	Shaders/nebula_front.comp
	Shaders/zodiacal.comp
	Shaders/starfield.vert
	Shaders/starfield.frag
)
set(SHADER_OUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders)
set(SHADER_HEADERS)
foreach(shader ${SHADER_SRC})
	get_filename_component(name ${shader} NAME)
	string(REPLACE "." "_" symbol ${name})
	set(spv ${SHADER_OUT_DIR}/${name}.spv)
	set(hdr ${SHADER_OUT_DIR}/${name}.h)
	add_custom_command(
		OUTPUT ${hdr}
		COMMAND ${CMAKE_COMMAND} -E make_directory ${SHADER_OUT_DIR}
		COMMAND ${GLSLANG_CMD} -V --target-env vulkan1.3 -o ${spv} ${CMAKE_CURRENT_SOURCE_DIR}/${shader}
		COMMAND ${CMAKE_COMMAND} -DINPUT=${spv} -DOUTPUT=${hdr} -DSYMBOL=spv_${symbol} -P ${CMAKE_CURRENT_SOURCE_DIR}/EmbedFile.cmake
		DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${shader} ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/atmosphere.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/shadow.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/frame.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/lights.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/brdf.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/exposure.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/veil.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/magnetar.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/preexp.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/viewcam.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/taa.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/envfilter.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/atmlut.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/material.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/meshshade.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/building.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/cityreach.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/cityfar.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/citynight.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/ssr.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/ssr_trace.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/rt.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/rtvertex.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/tilevertex.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/rtlight.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/rtsolid.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/plume.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/fireball.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/fireball_flow.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/firehue.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/gashue.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/shock.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/shock_ray.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/reentry_trail.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/fireglow.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/crashcolumn.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/particles.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/particle_update.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/particle_common.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/particle_light.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/surfdetail.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/tile_main.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/tilewater.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/swell.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/shelter.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/ocean.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/tilecity.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/tilecloud.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/texbspline.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/cloudshape.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/aurora.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/terraindetail.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/detailcore.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/groundmat.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/lampglow.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/skylut.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/smokevol.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/ring.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/galaxy.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/starfield.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/nebula.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/skyobjects.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/zodiacal.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/relativity.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/doppler.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/relsky.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/kerr.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/lensstars.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/lenscell.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/cosmicbg.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/runway.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/pad.glsl ${CMAKE_CURRENT_SOURCE_DIR}/Shaders/mark.glsl ${CMAKE_CURRENT_SOURCE_DIR}/EmbedFile.cmake ${GLSLANG_DEP}
		COMMENT "Compiling shader ${name}"
	)
	list(APPEND SHADER_HEADERS ${hdr})
endforeach()

# --------------------------------------------------------------------------

add_library(VulkanClient SHARED
	VulkanClient.cpp
	PerfLog.cpp
	PerfSensors.cpp
	VkContext.cpp
	VkTexture.cpp
	VkMesh.cpp
	Scene.cpp
	VObjects.cpp
	LegacyTex.cpp
	AO.cpp
	SSR.cpp
	RayTracing.cpp
	RTLighting.cpp
	TAA.cpp
	Clouds.cpp
	GroundTracks.cpp
	Fracture.cpp
	TornMap.cpp
	EnvProbe.cpp
	ViewCamera.cpp
	Fsr.cpp
	Fsr4.cpp
	GfxSettings.cpp
	StarSphere.cpp
	GalaxySky.cpp
	SkyAmbient.cpp
	BlackHoleLens.cpp
	StarBins.cpp
	${CMAKE_SOURCE_DIR}/Src/Orbiter/Kerr.cpp
	StarField.cpp
	Nebulae.cpp
	SkyObjects.cpp
	Zodiacal.cpp
	SkySettings.cpp
	Draw2D.cpp
	Sketchpad.cpp
	Fonts.cpp
	FrameState.cpp
	Particles.cpp
	ParticleStream.cpp
	ParticlePool.cpp
	Plumes.cpp
	Plasma.cpp
	ShockWaves.cpp
	WarpField.cpp
	PlasmaTrail.cpp
	ReentryTrail.cpp
	TileArchive.cpp
	ProcSurface.cpp
	SurfaceQuery.cpp
	ShoreField.cpp
	OceanFft.cpp
	WaterFx.cpp
	CrashFire.cpp
	BaseLamps.cpp
	LampMap.cpp
	RoomLight.cpp
	CrashBlast.cpp
	GroundStrike.cpp
	Fireball.cpp
	WaterSpray.cpp
	PlanetSurface.cpp
	Atmosphere.cpp
	Shadows.cpp
	PostFX.cpp
	MaterialConfig.cpp
	Input.cpp
	ScatterAssets.cpp
	ScatterField.cpp
	CityField.cpp
	CityFar.cpp
	CityKit.cpp
	TestInput.cpp
	RemoteControl.cpp
	ImageIO.cpp
	Vma.cpp
	${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
	${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp
	${SHADER_HEADERS}
)

target_include_directories(VulkanClient PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${ORBITER_SOURCE_SDK_INCLUDE_DIR}
	${SHADER_OUT_DIR}
	${vulkanmemoryallocator_SOURCE_DIR}/include
	${stb_SOURCE_DIR}
	${imgui_SOURCE_DIR}
	${imgui_SOURCE_DIR}/backends
	${implot_SOURCE_DIR}
)

target_link_libraries(VulkanClient PRIVATE
	${ORBITER_LIB}
	${ORBITER_SDK_LIB}
	SDL3::SDL3
	Vulkan::Vulkan
	zlib
)

add_dependencies(VulkanClient ${OrbiterTgt} Orbitersdk)

# AMD FSR 3 upscaler (FidelityFX SDK, MIT)
option(ORBITER_VK_FSR "Build the AMD FSR 3 upscaler into the Vulkan client" ON)
if(ORBITER_VK_FSR)
	include(ffx/FidelityFX.cmake)
	if(FFX_FOUND)
		target_link_libraries(VulkanClient PRIVATE ffx_fsr3_vk)
		target_compile_definitions(VulkanClient PRIVATE VKC_HAVE_FSR=1)
		# AMD FSR 4, opt-in (its loader and AMD's DLLs: ffx/Fsr4.cmake)
		option(ORBITER_VK_FSR4 "Build AMD FSR 4 (run from AMD's Windows DLLs) into the Vulkan client" ON)
		if(ORBITER_VK_FSR4)
			include(ffx/Fsr4.cmake)
			if(FSR4_FOUND)
				target_compile_definitions(VulkanClient PRIVATE VKC_HAVE_FSR4=1
					VKC_FSR4_LOADER_DLL_SHA256="${FSR4_LOADER_DLL_SHA256}" VKC_FSR4_UPSCALER_DLL_SHA256="${FSR4_UPSCALER_DLL_SHA256}")
				target_include_directories(VulkanClient PRIVATE ${FSR4_INCLUDE_DIRS})
				target_link_libraries(VulkanClient PRIVATE ${CMAKE_DL_LIBS})
				add_dependencies(VulkanClient ffx_vk_linux)
			endif()
		endif()
	endif()
endif()

set_target_properties(VulkanClient PROPERTIES
	FOLDER OVP
	PREFIX ""
	LIBRARY_OUTPUT_DIRECTORY ${ORBITER_BINARY_PLUGIN_DIR}
	INSTALL_RPATH "$ORIGIN;$ORIGIN/..;$ORIGIN/../.."
)

# ImGui fonts used by the Orbiter dialogs
add_custom_command(TARGET VulkanClient POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E make_directory ${ORBITER_BINARY_ROOT_DIR}/Fonts
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf
		${imgui_SOURCE_DIR}/misc/fonts/Cousine-Regular.ttf
		${CMAKE_SOURCE_DIR}/Extern/imgui/fa-solid-900.ttf
		${CMAKE_SOURCE_DIR}/Extern/imgui/Lekton-Bold.ttf
		${CMAKE_SOURCE_DIR}/Extern/imgui/architext.regular.ttf
		${CMAKE_SOURCE_DIR}/Extern/Fonts/Inter-Regular.ttf
		${CMAKE_SOURCE_DIR}/Extern/Fonts/Inter-Medium.ttf
		${CMAKE_SOURCE_DIR}/Extern/Fonts/Inter-SemiBold.ttf
		${CMAKE_SOURCE_DIR}/Extern/Fonts/JetBrainsMono-Regular.ttf
		${CMAKE_SOURCE_DIR}/Extern/Fonts/JetBrainsMono-Medium.ttf
		${CMAKE_SOURCE_DIR}/Extern/Fonts/JetBrainsMono-Bold.ttf
		${CMAKE_SOURCE_DIR}/Extern/Fonts/Lucide.ttf
		${ORBITER_BINARY_ROOT_DIR}/Fonts
)

install(TARGETS VulkanClient
	RUNTIME DESTINATION ${ORBITER_INSTALL_PLUGIN_DIR}
	LIBRARY DESTINATION ${ORBITER_INSTALL_PLUGIN_DIR}
)
