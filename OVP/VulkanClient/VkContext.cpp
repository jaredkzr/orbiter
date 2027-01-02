// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include <chrono>
#include <ctime>
#include "VkContext.h"
#include "GfxSettings.h"
#include "Fsr4.h"
#include <vector>
#include "OrbiterAPI.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <map>
#include <unordered_map>
#ifndef _WIN32
#include <execinfo.h>
#include <dlfcn.h>
#endif

namespace vkc {

static VmaAllocator g_allocator = VK_NULL_HANDLE; // (for the report of Check)

bool FixedFrames ()
{
	static const bool fixed = getenv ("ORBITER_VK_FRAMETIME") != nullptr;
	return fixed;
}

FrameStats &Stats ()
{
	static FrameStats s;
	return s;
}

// (VMA's device memory blocks: the frame-time log's counters)
static void VKAPI_PTR OnDeviceAlloc (VmaAllocator, uint32_t, VkDeviceMemory, VkDeviceSize size, void*)
{
	Stats ().memNew++, Stats ().memNewBytes += size;
}
static void VKAPI_PTR OnDeviceFree (VmaAllocator, uint32_t, VkDeviceMemory, VkDeviceSize, void*)
{
	Stats ().memFree++;
}

// ORBITER_VK_MEMLOG=1: the live buffers by where they were made (three
// callers up; module + offset, for addr2line), logged with the heaps
namespace memlog {
	struct Site { void *pc[3] = {}; };
	struct Tally { size_t count = 0; VkDeviceSize bytes = 0; Site site; };
	static std::unordered_map<VkBuffer, std::pair<uint64_t, VkDeviceSize>> live; // buffer -> (site key, size)
	static std::unordered_map<uint64_t, Tally> sites;
	static std::mutex mtx; // (buffers are made on worker threads too)
	static bool On ()
	{
		static const bool on = [] { const char *e = getenv ("ORBITER_VK_MEMLOG"); return e && *e && *e != '0'; } ();
		return on;
	}
	static void Add (VkBuffer b, VkDeviceSize size)
	{
		if (!On () || !b) return;
		Site s;
#ifndef _WIN32
		void *bt[5] = {};
		int n = backtrace (bt, 5);
		for (int i = 2; i < n && i < 5; i++) s.pc[i - 2] = bt[i];
#endif
		uint64_t key = (uint64_t)(uintptr_t)s.pc[0] * 31 + (uint64_t)(uintptr_t)s.pc[1] * 7 + (uint64_t)(uintptr_t)s.pc[2];
		std::lock_guard<std::mutex> lk (mtx);
		Tally &t = sites[key];
		t.site = s, t.count++, t.bytes += size;
		live[b] = { key, size };
	}
	static void Remove (VkBuffer b)
	{
		if (!On () || !b) return;
		std::lock_guard<std::mutex> lk (mtx);
		auto it = live.find (b);
		if (it == live.end ()) return;
		Tally &t = sites[it->second.first];
		t.count--, t.bytes -= it->second.second;
		live.erase (it);
	}
	static void Log ()
	{
		if (!On ()) return;
		std::lock_guard<std::mutex> lk (mtx);
		std::multimap<VkDeviceSize, const Tally*, std::greater<VkDeviceSize>> top;
		for (auto &kv : sites) if (kv.second.count) top.emplace (kv.second.bytes, &kv.second);
		int k = 0;
		for (auto &kv : top) {
			if (k++ == 12) break;
			char where[3][160] = {};
			for (int i = 0; i < 3; i++) {
				void *pc = kv.second->site.pc[i];
#ifndef _WIN32
				Dl_info di;
				if (pc && dladdr (pc, &di) && di.dli_fname) {
					const char *f = strrchr (di.dli_fname, '/');
					snprintf (where[i], sizeof (where[i]), "%s+0x%lx", f ? f + 1 : di.dli_fname, (unsigned long)((char*)pc - (char*)di.dli_fbase - 1));
				} else
#endif
				snprintf (where[i], sizeof (where[i]), "%p", pc);
			}
			oapiWriteLogV ("VulkanClient: buffers %6zu, %6llu MB from %s < %s < %s", kv.second->count,
				(unsigned long long)(kv.second->bytes >> 20), where[0], where[1], where[2]);
		}
	}
}

void LogHeaps ()
{
	if (!g_allocator) return;
	VmaBudget b[VK_MAX_MEMORY_HEAPS];
	vmaGetHeapBudgets (g_allocator, b);
	const VkPhysicalDeviceMemoryProperties *mp;
	vmaGetMemoryProperties (g_allocator, &mp);
	for (uint32_t i = 0; i < mp->memoryHeapCount; i++)
		// (usage and budget: the driver's with VK_EXT_memory_budget, else VMA's estimate)
		oapiWriteLogV ("VulkanClient: heap %u: %u allocations, %llu MB allocated, %llu MB in blocks (process use %llu of a budget of %llu MB)", i, b[i].statistics.allocationCount,
			(unsigned long long)(b[i].statistics.allocationBytes >> 20), (unsigned long long)(b[i].statistics.blockBytes >> 20),
			(unsigned long long)(b[i].usage >> 20), (unsigned long long)(b[i].budget >> 20));
	memlog::Log ();
}

bool PreExposed ()
{
	static const bool on = [] { const char *e = getenv ("ORBITER_VK_SCENE32"); return !(e && atoi (e) != 0); } ();
	return on;
}

VkFormat HdrFormat ()
{
	return !PreExposed () ? VK_FORMAT_R32G32B32A32_SFLOAT : VK_FORMAT_R16G16B16A16_SFLOAT;
}

double FrameDt (double measured)
{
	static const double fixed = getenv ("ORBITER_VK_FRAMETIME") ? atof (getenv ("ORBITER_VK_FRAMETIME")) : 0.0;
	return fixed > 0.0 ? fixed : measured;
}

void Check (VkResult res, const char *what)
{
	if (res != VK_SUCCESS)
		oapiWriteLogError ("VulkanClient: %s failed (VkResult %d)", what, (int)res);
	// (out of memory, or over the heap limits set below: stop here, before a
	// runaway can starve the system; the driver can hang a process killed later)
	if (res == VK_ERROR_OUT_OF_DEVICE_MEMORY || res == VK_ERROR_OUT_OF_HOST_MEMORY) {
		LogHeaps ();
		oapiWriteLogError ("VulkanClient: out of GPU memory (heap limits: ORBITER_VK_HEAP_LIMIT_MB); stopping");
		std::abort ();
	}
}

static VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback (VkDebugUtilsMessageSeverityFlagBitsEXT severity,
	VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT *data, void *)
{
	if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)
		oapiWriteLogV ("VulkanClient [validation]: %s", data->pMessage);
	return VK_FALSE;
}

// ======================================================================
// Initialisation

bool Context::Init (SDL_Window *wnd, bool enableValidation, bool offscreenMode)
{
	window = wnd;
	offscreen = offscreenMode;
	sceneFormat = HdrFormat ();

	// Instance
	std::vector<const char*> extensions;
	if (!offscreen) {
		Uint32 nSdlExt = 0;
		const char *const *sdlExt = SDL_Vulkan_GetInstanceExtensions (&nSdlExt);
		if (sdlExt) extensions.assign (sdlExt, sdlExt + nSdlExt);
	}
	std::vector<const char*> layers;
	if (enableValidation) {
		uint32_t nLayer = 0;
		vkEnumerateInstanceLayerProperties (&nLayer, nullptr);
		std::vector<VkLayerProperties> avail (nLayer);
		vkEnumerateInstanceLayerProperties (&nLayer, avail.data());
		for (auto &l : avail)
			if (!strcmp (l.layerName, "VK_LAYER_KHRONOS_validation")) {
				layers.push_back ("VK_LAYER_KHRONOS_validation");
				extensions.push_back (VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
			}
		if (layers.empty())
			oapiWriteLog ((char*)"VulkanClient: validation layer not available");
	}

	VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
	app.pApplicationName = "Orbiter";
	app.pEngineName = "Orbiter VulkanClient";
	app.apiVersion = VK_API_VERSION_1_3;

	VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
	ici.pApplicationInfo = &app;
	ici.enabledExtensionCount = (uint32_t)extensions.size();
	ici.ppEnabledExtensionNames = extensions.data();
	ici.enabledLayerCount = (uint32_t)layers.size();
	ici.ppEnabledLayerNames = layers.data();
	if (vkCreateInstance (&ici, nullptr, &instance) != VK_SUCCESS) {
		oapiWriteLogError ("VulkanClient: could not create Vulkan 1.3 instance");
		return false;
	}

	if (!layers.empty()) {
		auto createMessenger = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr (instance, "vkCreateDebugUtilsMessengerEXT");
		VkDebugUtilsMessengerCreateInfoEXT dci{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
		dci.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
		dci.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
		dci.pfnUserCallback = DebugCallback;
		if (createMessenger) createMessenger (instance, &dci, nullptr, &debugMessenger);
	}

	if (!offscreen && !SDL_Vulkan_CreateSurface (window, instance, nullptr, &surface)) {
		oapiWriteLogError ("VulkanClient: could not create window surface: %s", SDL_GetError());
		return false;
	}

	// Physical device: prefer a discrete GPU with a graphics+present queue and Vulkan 1.3
	uint32_t nDev = 0;
	vkEnumeratePhysicalDevices (instance, &nDev, nullptr);
	std::vector<VkPhysicalDevice> devs (nDev);
	vkEnumeratePhysicalDevices (instance, &nDev, devs.data());
	int bestScore = -1;
	for (auto pd : devs) {
		VkPhysicalDeviceProperties props;
		vkGetPhysicalDeviceProperties (pd, &props);
		if (props.apiVersion < VK_API_VERSION_1_3) continue;
		uint32_t nq = 0;
		vkGetPhysicalDeviceQueueFamilyProperties (pd, &nq, nullptr);
		std::vector<VkQueueFamilyProperties> qprops (nq);
		vkGetPhysicalDeviceQueueFamilyProperties (pd, &nq, qprops.data());
		for (uint32_t q = 0; q < nq; q++) {
			VkBool32 present = offscreen ? VK_TRUE : VK_FALSE;
			if (!offscreen) vkGetPhysicalDeviceSurfaceSupportKHR (pd, q, surface, &present);
			if ((qprops[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
				int score = (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 :
				             props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1);
				if (score > bestScore) {
					bestScore = score;
					physicalDevice = pd;
					queueFamily = q;
				}
				break;
			}
		}
	}
	if (!physicalDevice) {
		oapiWriteLogError ("VulkanClient: no Vulkan 1.3 device with graphics and present support found");
		return false;
	}
	vkGetPhysicalDeviceProperties (physicalDevice, &deviceProps);
	vkGetPhysicalDeviceFeatures (physicalDevice, &deviceFeatures);
	oapiWriteLogV ("VulkanClient: using device %s", deviceProps.deviceName);

	// the render scale and the multisampling of the 3D scene (the graphics
	// settings, GfxSettings; changed when a session starts: Reconfigure)
	renderScale = std::clamp (Gfx ().renderScale, 0.25f, 2.0f);
	oapiWriteLogV ("VulkanClient: render scale %.2f", renderScale);
	sceneSamples = SupportedSamples (Gfx ().SceneSamples ());
	oapiWriteLogV ("VulkanClient: %dx multisampling", (int)sceneSamples);

	// Logical device: the graphics queue, and a queue for async compute (of
	// a compute family, else a second of the graphics family), low priority
	float prio[2] = { 1.0f, 0.0f };
	VkDeviceQueueCreateInfo qci[2]{};
	uint32_t nQueueInfo = 1;
	qci[0].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
	qci[0].queueFamilyIndex = queueFamily;
	qci[0].queueCount = 1;
	qci[0].pQueuePriorities = prio;
	int computeIndex = -1; // (in its family)
	{
		const char *e = getenv ("ORBITER_VK_ASYNC_COMPUTE");
		uint32_t nq = 0;
		vkGetPhysicalDeviceQueueFamilyProperties (physicalDevice, &nq, nullptr);
		std::vector<VkQueueFamilyProperties> qp (nq);
		vkGetPhysicalDeviceQueueFamilyProperties (physicalDevice, &nq, qp.data());
		if (!e || atoi (e)) {
			for (uint32_t q = 0; q < nq && computeIndex < 0; q++)
				if ((qp[q].queueFlags & VK_QUEUE_COMPUTE_BIT) && !(qp[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) && qp[q].timestampValidBits)
					computeFamily = q, computeIndex = 0;
			if (computeIndex < 0 && qp[queueFamily].queueCount > 1)
				computeFamily = queueFamily, computeIndex = 1;
		}
		if (computeIndex == 1) qci[0].queueCount = 2;
		else if (computeIndex == 0) {
			qci[1].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
			qci[1].queueFamilyIndex = computeFamily;
			qci[1].queueCount = 1;
			qci[1].pQueuePriorities = prio + 1;
			nQueueInfo = 2;
		}
	}

	// supported features: the upscaler's compute shaders use 16-bit
	// arithmetic and wave size control where the device has them
	VkPhysicalDeviceCoherentMemoryFeaturesAMD sCoh{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COHERENT_MEMORY_FEATURES_AMD};
	VkPhysicalDeviceVulkan12Features s12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
	VkPhysicalDeviceVulkan13Features s13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
	VkPhysicalDeviceFeatures2 sf{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
	sf.pNext = &s12, s12.pNext = &s13;
	uint32_t nExt = 0;
	vkEnumerateDeviceExtensionProperties (physicalDevice, nullptr, &nExt, nullptr);
	std::vector<VkExtensionProperties> exts (nExt);
	vkEnumerateDeviceExtensionProperties (physicalDevice, nullptr, &nExt, exts.data());
	auto hasExt = [&](const char *name) {
		for (auto &e : exts) if (!strcmp (e.extensionName, name)) return true;
		return false;
	};
	bool coherent = hasExt (VK_AMD_DEVICE_COHERENT_MEMORY_EXTENSION_NAME);
	if (coherent) s13.pNext = &sCoh;
	// hardware ray queries (reflections)
	VkPhysicalDeviceAccelerationStructureFeaturesKHR sAS{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
	VkPhysicalDeviceRayQueryFeaturesKHR sRQ{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
	bool rtExt = hasExt (VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) && hasExt (VK_KHR_RAY_QUERY_EXTENSION_NAME) &&
		hasExt (VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
	if (const char *e = getenv ("ORBITER_VK_RT")) rtExt = rtExt && atoi (e) != 0;
	if (rtExt) sRQ.pNext = sf.pNext, sAS.pNext = &sRQ, sf.pNext = &sAS;
	vkGetPhysicalDeviceFeatures2 (physicalDevice, &sf);
	rayTracing = rtExt && sAS.accelerationStructure && sRQ.rayQuery && s12.bufferDeviceAddress &&
		s12.runtimeDescriptorArray && s12.descriptorBindingPartiallyBound &&
		s12.shaderSampledImageArrayNonUniformIndexing && s12.descriptorBindingSampledImageUpdateAfterBind;
	oapiWriteLogV ("VulkanClient: hardware ray queries: %s", rayTracing ? "yes" : "no");

	VkPhysicalDeviceCoherentMemoryFeaturesAMD fCoh{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COHERENT_MEMORY_FEATURES_AMD};
	fCoh.deviceCoherentMemory = sCoh.deviceCoherentMemory;
	VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
	f12.shaderFloat16 = s12.shaderFloat16;
	f12.timelineSemaphore = VK_TRUE;
	// (the particles' texture table: a texture per particle within a draw)
	f12.shaderSampledImageArrayNonUniformIndexing = s12.shaderSampledImageArrayNonUniformIndexing;
	VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
	f13.dynamicRendering = VK_TRUE;
	f13.synchronization2 = VK_TRUE;
	f13.shaderDemoteToHelperInvocation = VK_TRUE; // discard in the 2D shader
	f13.subgroupSizeControl = s13.subgroupSizeControl;
	f13.computeFullSubgroups = s13.computeFullSubgroups;
	VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
	f2.pNext = &f12, f12.pNext = &f13;
	if (coherent && sCoh.deviceCoherentMemory) f13.pNext = &fCoh;
	VkPhysicalDeviceAccelerationStructureFeaturesKHR fAS{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
	VkPhysicalDeviceRayQueryFeaturesKHR fRQ{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
	if (rayTracing) {
		fAS.accelerationStructure = VK_TRUE;
		fRQ.rayQuery = VK_TRUE;
		f12.bufferDeviceAddress = VK_TRUE;
		f12.runtimeDescriptorArray = VK_TRUE;
		f12.descriptorBindingPartiallyBound = VK_TRUE;
		f12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
		f12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
		f12.descriptorBindingVariableDescriptorCount = s12.descriptorBindingVariableDescriptorCount;
		fRQ.pNext = f2.pNext, fAS.pNext = &fRQ, f2.pNext = &fAS;
	}
	f2.features.samplerAnisotropy = deviceFeatures.samplerAnisotropy;
	f2.features.depthBounds = deviceFeatures.depthBounds; // (the sky's veil over bodies beyond the air: Atmosphere)
	f2.features.textureCompressionBC = deviceFeatures.textureCompressionBC;
	f2.features.largePoints = deviceFeatures.largePoints;
	f2.features.shaderInt16 = deviceFeatures.shaderInt16;
	// (buffer device addresses also without ray tracing: tile meshes)
	deviceAddress = s12.bufferDeviceAddress;
	if (deviceAddress) f12.bufferDeviceAddress = VK_TRUE;
	f2.features.independentBlend = deviceFeatures.independentBlend; // (colour and reactive mask of plumes and particles)
	// FSR 4 (chosen and installed: Fsr4.h): what its network's shaders use, where the
	// device has it - 8 and 16 bit arithmetic and storage, the integer dot product,
	// storage images without a format, derivatives in compute shaders
	VkPhysicalDeviceVulkan11Features f11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
	VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR fDer{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR};
	VkPhysicalDeviceCooperativeMatrixFeaturesKHR fCm{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR};
#ifdef VK_EXT_SHADER_FLOAT8_EXTENSION_NAME
	VkPhysicalDeviceShaderFloat8FeaturesEXT fF8{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT8_FEATURES_EXT};
#endif
	bool derivatives = false, coopMatrix = false, float8 = false;
	if (Gfx ().UseFsr4 () && Fsr4Backend::Available ()) {
		VkPhysicalDeviceVulkan11Features s11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES};
		VkPhysicalDeviceComputeShaderDerivativesFeaturesKHR sDer{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COMPUTE_SHADER_DERIVATIVES_FEATURES_KHR};
		VkPhysicalDeviceFeatures2 q{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
		q.pNext = &s11;
		if (hasExt (VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME)) s11.pNext = &sDer;
		// (its network's matrix products: cooperative matrices, 8 bit floats)
		VkPhysicalDeviceCooperativeMatrixFeaturesKHR sCm{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_COOPERATIVE_MATRIX_FEATURES_KHR};
		if (hasExt (VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME)) sCm.pNext = q.pNext, q.pNext = &sCm;
#ifdef VK_EXT_SHADER_FLOAT8_EXTENSION_NAME
		VkPhysicalDeviceShaderFloat8FeaturesEXT sF8{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_FLOAT8_FEATURES_EXT};
		if (hasExt (VK_EXT_SHADER_FLOAT8_EXTENSION_NAME)) sF8.pNext = q.pNext, q.pNext = &sF8;
#endif
		vkGetPhysicalDeviceFeatures2 (physicalDevice, &q);
		f12.vulkanMemoryModel = s12.vulkanMemoryModel;
		f12.vulkanMemoryModelDeviceScope = s12.vulkanMemoryModelDeviceScope;
		f11.variablePointers = s11.variablePointers, f11.variablePointersStorageBuffer = s11.variablePointersStorageBuffer;
		if (sCm.cooperativeMatrix) {
			fCm.cooperativeMatrix = VK_TRUE;
			fCm.pNext = f2.pNext, f2.pNext = &fCm;
			coopMatrix = true;
		}
#ifdef VK_EXT_SHADER_FLOAT8_EXTENSION_NAME
		if (sF8.shaderFloat8) {
			fF8.shaderFloat8 = VK_TRUE, fF8.shaderFloat8CooperativeMatrix = sF8.shaderFloat8CooperativeMatrix && coopMatrix;
			fF8.pNext = f2.pNext, f2.pNext = &fF8;
			float8 = true;
		}
#endif
		f11.storageBuffer16BitAccess = s11.storageBuffer16BitAccess;
		f11.uniformAndStorageBuffer16BitAccess = s11.uniformAndStorageBuffer16BitAccess;
		f12.shaderInt8 = s12.shaderInt8;
		f12.storageBuffer8BitAccess = s12.storageBuffer8BitAccess;
		f12.uniformAndStorageBuffer8BitAccess = s12.uniformAndStorageBuffer8BitAccess;
		f13.shaderIntegerDotProduct = s13.shaderIntegerDotProduct;
		f13.maintenance4 = s13.maintenance4;
		f2.features.shaderStorageImageWriteWithoutFormat = deviceFeatures.shaderStorageImageWriteWithoutFormat;
		f2.features.shaderStorageImageReadWithoutFormat = deviceFeatures.shaderStorageImageReadWithoutFormat;
		f2.features.shaderStorageImageExtendedFormats = deviceFeatures.shaderStorageImageExtendedFormats;
		f2.features.shaderImageGatherExtended = deviceFeatures.shaderImageGatherExtended;
		f11.pNext = f2.pNext, f2.pNext = &f11;
		if (sDer.computeDerivativeGroupQuads || sDer.computeDerivativeGroupLinear) {
			fDer.computeDerivativeGroupQuads = sDer.computeDerivativeGroupQuads;
			fDer.computeDerivativeGroupLinear = sDer.computeDerivativeGroupLinear;
			fDer.pNext = f2.pNext, f2.pNext = &fDer;
			derivatives = true;
		}
	}

	std::vector<const char*> devExt;
	if (!offscreen) devExt.push_back (VK_KHR_SWAPCHAIN_EXTENSION_NAME);
	if (coherent && sCoh.deviceCoherentMemory) devExt.push_back (VK_AMD_DEVICE_COHERENT_MEMORY_EXTENSION_NAME);
	// (the driver's heap use and budget: the frame-time log, the terrain's memory budget)
	memoryBudget = hasExt (VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
	if (memoryBudget) devExt.push_back (VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
	if (derivatives) devExt.push_back (VK_KHR_COMPUTE_SHADER_DERIVATIVES_EXTENSION_NAME);
	if (coopMatrix) devExt.push_back (VK_KHR_COOPERATIVE_MATRIX_EXTENSION_NAME);
#ifdef VK_EXT_SHADER_FLOAT8_EXTENSION_NAME
	if (float8) devExt.push_back (VK_EXT_SHADER_FLOAT8_EXTENSION_NAME);
#endif
	if (rayTracing) {
		devExt.push_back (VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
		devExt.push_back (VK_KHR_RAY_QUERY_EXTENSION_NAME);
		devExt.push_back (VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
	}
	VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
	dci.pNext = &f2;
	dci.queueCreateInfoCount = nQueueInfo;
	dci.pQueueCreateInfos = qci;
	dci.enabledExtensionCount = (uint32_t)devExt.size();
	dci.ppEnabledExtensionNames = devExt.data();
	if (vkCreateDevice (physicalDevice, &dci, nullptr, &device) != VK_SUCCESS) {
		oapiWriteLogError ("VulkanClient: could not create logical device");
		return false;
	}
	vkGetDeviceQueue (device, queueFamily, 0, &queue);
	if (computeIndex >= 0) vkGetDeviceQueue (device, computeFamily, (uint32_t)computeIndex, &computeQueue);
	sharedFamilies[0] = queueFamily, sharedFamilies[1] = computeFamily;
	oapiWriteLogV ("VulkanClient: async compute: %s", computeIndex < 0 ? "no" : computeFamily != queueFamily ? "a compute queue" : "a second graphics queue");
	{
		VkSemaphoreTypeCreateInfo tci{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
		tci.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
		VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		sci.pNext = &tci;
		VK_CHECK(vkCreateSemaphore (device, &sci, nullptr, &frameTimeline));
	}
	if (rayTracing) {
		rt.createAS = (PFN_vkCreateAccelerationStructureKHR)vkGetDeviceProcAddr (device, "vkCreateAccelerationStructureKHR");
		rt.destroyAS = (PFN_vkDestroyAccelerationStructureKHR)vkGetDeviceProcAddr (device, "vkDestroyAccelerationStructureKHR");
		rt.buildSizes = (PFN_vkGetAccelerationStructureBuildSizesKHR)vkGetDeviceProcAddr (device, "vkGetAccelerationStructureBuildSizesKHR");
		rt.cmdBuild = (PFN_vkCmdBuildAccelerationStructuresKHR)vkGetDeviceProcAddr (device, "vkCmdBuildAccelerationStructuresKHR");
		rt.asAddress = (PFN_vkGetAccelerationStructureDeviceAddressKHR)vkGetDeviceProcAddr (device, "vkGetAccelerationStructureDeviceAddressKHR");
		rayTracing = rt.createAS && rt.destroyAS && rt.buildSizes && rt.cmdBuild && rt.asAddress;
	}

	VmaAllocatorCreateInfo aci{};
	aci.vulkanApiVersion = VK_API_VERSION_1_3;
	aci.physicalDevice = physicalDevice;
	aci.device = device;
	aci.instance = instance;
	if (rayTracing || deviceAddress) aci.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
	// Heap limits: allocations past them fail (and Check stops the client)
	// rather than spilling video memory into system memory until the system
	// runs out. Device memory: 90% of it; the others (system memory the GPU
	// sees): 4 GB. ORBITER_VK_HEAP_LIMIT_MB: one limit for all heaps.
	VkPhysicalDeviceMemoryProperties mp;
	vkGetPhysicalDeviceMemoryProperties (physicalDevice, &mp);
	std::vector<VkDeviceSize> heapLimit (mp.memoryHeapCount);
	const char *lim = getenv ("ORBITER_VK_HEAP_LIMIT_MB");
	for (uint32_t i = 0; i < mp.memoryHeapCount; i++) {
		VkDeviceSize sz = mp.memoryHeaps[i].size;
		if (lim && atoi (lim) > 0) heapLimit[i] = std::min (sz, (VkDeviceSize)atoi (lim) << 20);
		else if (mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) heapLimit[i] = sz / 10 * 9;
		else heapLimit[i] = std::min (sz, (VkDeviceSize)4 << 30);
		oapiWriteLogV ("VulkanClient: memory heap %u: %llu MB, limit %llu MB", i, (unsigned long long)(sz >> 20), (unsigned long long)(heapLimit[i] >> 20));
	}
	aci.pHeapSizeLimit = heapLimit.data();
	if (memoryBudget) aci.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
	oapiWriteLogV ("VulkanClient: memory budget from the driver (VK_EXT_memory_budget): %s", memoryBudget ? "yes" : "no (VMA's estimate)");
	static const VmaDeviceMemoryCallbacks memCb = { OnDeviceAlloc, OnDeviceFree, nullptr };
	aci.pDeviceMemoryCallbacks = &memCb;
	VK_CHECK(vmaCreateAllocator (&aci, &allocator));
	g_allocator = allocator;

	// Per-frame resources
	for (auto &f : frames) {
		VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
		pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
		pci.queueFamilyIndex = queueFamily;
		VK_CHECK(vkCreateCommandPool (device, &pci, nullptr, &f.pool));
		VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
		cai.commandPool = f.pool;
		cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		cai.commandBufferCount = 1;
		VK_CHECK(vkAllocateCommandBuffers (device, &cai, &f.cmd));
		VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		VK_CHECK(vkCreateSemaphore (device, &sci, nullptr, &f.imageAvailable));
		VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
		fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
		VK_CHECK(vkCreateFence (device, &fci, nullptr, &f.inFlight));
	}
	profiling = gpuTiming;
	if (const char *e = getenv ("ORBITER_VK_PROFILE")) profiling = profileLog = atoi (e) != 0;
	if (profiling) {
		timestampPeriod = deviceProps.limits.timestampPeriod;
		for (auto &f : frames) {
			VkQueryPoolCreateInfo qci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
			qci.queryType = VK_QUERY_TYPE_TIMESTAMP;
			qci.queryCount = MAX_MARKS;
			VK_CHECK(vkCreateQueryPool (device, &qci, nullptr, &f.queries));
		}
	}
	VkCommandPoolCreateInfo upci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
	upci.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
	upci.queueFamilyIndex = queueFamily;
	VK_CHECK(vkCreateCommandPool (device, &upci, nullptr, &uploadPool));

	return CreateSwapchain ();
}

void Context::Drain ()
{
	if (!device) return;
	SubmitPending ();
	WaitIdle ();
	for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) FlushDeferred (i);
	captures.clear (); // (waited for)
}

void Context::Shutdown ()
{
	if (!device) return;
	SendUploads ();
	vkDeviceWaitIdle (device);
	FinishUploads (0);
	for (PendingUpload &u : freeUploads) vkDestroyFence (device, u.done, nullptr);
	freeUploads.clear ();
	for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; i++) {
		FlushDeferred (i);
		captures.clear ();
		for (auto &b : frames[i].transient) DestroyBuffer (b);
		frames[i].transient.clear();
		vkDestroyCommandPool (device, frames[i].pool, nullptr);
		vkDestroySemaphore (device, frames[i].imageAvailable, nullptr);
		vkDestroyFence (device, frames[i].inFlight, nullptr);
		if (frames[i].queries) vkDestroyQueryPool (device, frames[i].queries, nullptr);
	}
	vkDestroyCommandPool (device, uploadPool, nullptr);
	vkDestroySemaphore (device, frameTimeline, nullptr);
	DestroySwapchain ();
	for (VmaPool &p : pools) if (p) vmaDestroyPool (allocator, p), p = nullptr;
	vmaDestroyAllocator (allocator);
	vkDestroyDevice (device, nullptr);
	if (surface) vkDestroySurfaceKHR (instance, surface, nullptr);
	if (debugMessenger) {
		auto destroyMessenger = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr (instance, "vkDestroyDebugUtilsMessengerEXT");
		if (destroyMessenger) destroyMessenger (instance, debugMessenger, nullptr);
	}
	vkDestroyInstance (instance, nullptr);
	device = VK_NULL_HANDLE;
}

// ======================================================================
// Swapchain

bool Context::CreateSwapchain ()
{
	if (offscreen) {
		// render targets in place of a swapchain, one per frame in flight
		colorFormat = VK_FORMAT_B8G8R8A8_SRGB;
		extent = offscreenExtent;
		swapchainImageCount = FRAMES_IN_FLIGHT;
		offImages.resize (swapchainImageCount);
		swapImages.resize (swapchainImageCount);
		swapViews.resize (swapchainImageCount);
		for (uint32_t i = 0; i < swapchainImageCount; i++) {
			VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
			ici.imageType = VK_IMAGE_TYPE_2D;
			ici.format = colorFormat;
			ici.extent = { extent.width, extent.height, 1 };
			ici.mipLevels = 1;
			ici.arrayLayers = 1;
			ici.samples = VK_SAMPLE_COUNT_1_BIT;
			ici.tiling = VK_IMAGE_TILING_OPTIMAL;
			ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
			VmaAllocationCreateInfo aci{};
			aci.usage = VMA_MEMORY_USAGE_AUTO;
			VK_CHECK(vmaCreateImage (allocator, &ici, &aci, &offImages[i].image, &offImages[i].alloc, nullptr));
			VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
			vci.image = offImages[i].image;
			vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
			vci.format = colorFormat;
			vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			VK_CHECK(vkCreateImageView (device, &vci, nullptr, &offImages[i].view));
			swapImages[i] = offImages[i].image;
			swapViews[i] = offImages[i].view;
		}
	} else {
		VkSurfaceCapabilitiesKHR caps;
		VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR (physicalDevice, surface, &caps));

		uint32_t nFmt = 0;
		vkGetPhysicalDeviceSurfaceFormatsKHR (physicalDevice, surface, &nFmt, nullptr);
		std::vector<VkSurfaceFormatKHR> fmts (nFmt);
		vkGetPhysicalDeviceSurfaceFormatsKHR (physicalDevice, surface, &nFmt, fmts.data());
		VkSurfaceFormatKHR fmt = fmts[0];
		for (auto &f : fmts)
			if ((f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB) &&
				f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { fmt = f; break; }
		colorFormat = fmt.format;

		if (caps.currentExtent.width != 0xFFFFFFFF) {
			extent = caps.currentExtent;
		} else {
			int w, h;
			SDL_GetWindowSizeInPixels (window, &w, &h);
			extent.width = std::clamp ((uint32_t)w, caps.minImageExtent.width, caps.maxImageExtent.width);
			extent.height = std::clamp ((uint32_t)h, caps.minImageExtent.height, caps.maxImageExtent.height);
		}
		if (!extent.width || !extent.height) return false; // minimised

		uint32_t nImg = std::max (caps.minImageCount + 1, 3u);
		if (caps.maxImageCount) nImg = std::min (nImg, caps.maxImageCount);

		VkSwapchainCreateInfoKHR sci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
		sci.surface = surface;
		sci.minImageCount = nImg;
		sci.imageFormat = fmt.format;
		sci.imageColorSpace = fmt.colorSpace;
		sci.imageExtent = extent;
		sci.imageArrayLayers = 1;
		sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
		sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
		sci.preTransform = caps.currentTransform;
		sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
		sci.presentMode = VK_PRESENT_MODE_FIFO_KHR; // vsync, always supported
		sci.clipped = VK_TRUE;
		if (vkCreateSwapchainKHR (device, &sci, nullptr, &swapchain) != VK_SUCCESS) {
			oapiWriteLogError ("VulkanClient: could not create swapchain");
			return false;
		}

		vkGetSwapchainImagesKHR (device, swapchain, &swapchainImageCount, nullptr);
		swapImages.resize (swapchainImageCount);
		vkGetSwapchainImagesKHR (device, swapchain, &swapchainImageCount, swapImages.data());
		swapViews.resize (swapchainImageCount);
		renderFinished.resize (swapchainImageCount);
		for (uint32_t i = 0; i < swapchainImageCount; i++) {
			VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
			vci.image = swapImages[i];
			vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
			vci.format = colorFormat;
			vci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
			VK_CHECK(vkCreateImageView (device, &vci, nullptr, &swapViews[i]));
			VkSemaphoreCreateInfo semi{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
			VK_CHECK(vkCreateSemaphore (device, &semi, nullptr, &renderFinished[i]));
		}

	}

	// scene images at the render size
	renderExtent = { std::max (1u, (uint32_t)std::lround (extent.width * renderScale)),
	                 std::max (1u, (uint32_t)std::lround (extent.height * renderScale)) };

	// Depth buffer
	VkImageCreateInfo ici{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	ici.imageType = VK_IMAGE_TYPE_2D;
	ici.format = depthFormat;
	ici.extent = { renderExtent.width, renderExtent.height, 1 };
	ici.mipLevels = 1;
	ici.arrayLayers = 1;
	ici.samples = sceneSamples; // the depth buffer belongs to the (multisampled) scene
	ici.tiling = VK_IMAGE_TILING_OPTIMAL;
	ici.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT; // (read by the upscaler; Scene::RenderPrepass)
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	VK_CHECK(vmaCreateImage (allocator, &ici, &aci, &depth.image, &depth.alloc, nullptr));
	VkImageViewCreateInfo dvci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	dvci.image = depth.image;
	dvci.viewType = VK_IMAGE_VIEW_TYPE_2D;
	dvci.format = depthFormat;
	dvci.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
	VK_CHECK(vkCreateImageView (device, &dvci, nullptr, &depth.view));

	// HDR colour image for the 3D scene
	VkImageCreateInfo sci2{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
	sci2.imageType = VK_IMAGE_TYPE_2D;
	sci2.format = sceneFormat;
	sci2.extent = { renderExtent.width, renderExtent.height, 1 };
	sci2.mipLevels = 1;
	sci2.arrayLayers = 1;
	sci2.samples = VK_SAMPLE_COUNT_1_BIT;
	sci2.tiling = VK_IMAGE_TILING_OPTIMAL;
	sci2.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT; // (copied for reflections)
	VK_CHECK(vmaCreateImage (allocator, &sci2, &aci, &sceneColor.image, &sceneColor.alloc, nullptr));
	VkImageViewCreateInfo svci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	svci.image = sceneColor.image;
	svci.viewType = VK_IMAGE_VIEW_TYPE_2D;
	svci.format = sceneFormat;
	svci.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
	VK_CHECK(vkCreateImageView (device, &svci, nullptr, &sceneColor.view));
	if (sceneSamples != VK_SAMPLE_COUNT_1_BIT) {
		sci2.samples = sceneSamples;
		sci2.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
		VK_CHECK(vmaCreateImage (allocator, &sci2, &aci, &sceneColorMS.image, &sceneColorMS.alloc, nullptr));
		svci.image = sceneColorMS.image;
		VK_CHECK(vkCreateImageView (device, &svci, nullptr, &sceneColorMS.view));
	}
	swapchainGeneration++;
	return true;
}

void Context::DestroySwapchain ()
{
	DestroyImage (depth);
	DestroyImage (sceneColor);
	DestroyImage (sceneColorMS);
	if (offscreen) {
		for (auto &img : offImages) DestroyImage (img);
		offImages.clear();
		swapImages.clear();
		swapViews.clear();
		return;
	}
	for (auto v : swapViews) vkDestroyImageView (device, v, nullptr);
	for (auto s : renderFinished) vkDestroySemaphore (device, s, nullptr);
	swapViews.clear();
	renderFinished.clear();
	if (swapchain) vkDestroySwapchainKHR (device, swapchain, nullptr);
	swapchain = VK_NULL_HANDLE;
}

VkSampleCountFlagBits Context::SupportedSamples (int req) const
{
	VkSampleCountFlags ok = deviceProps.limits.framebufferColorSampleCounts & deviceProps.limits.framebufferDepthSampleCounts;
	for (int n = 8; n > 1; n >>= 1)
		if (n <= req && (ok & n)) return (VkSampleCountFlagBits)n;
	return VK_SAMPLE_COUNT_1_BIT;
}

void Context::Reconfigure (float scale, int samples)
{
	scale = std::clamp (scale, 0.25f, 2.0f);
	VkSampleCountFlagBits s = SupportedSamples (samples);
	if (scale == renderScale && s == sceneSamples) return;
	oapiWriteLogV ("VulkanClient: render scale %.2f, %dx multisampling", scale, (int)s);
	renderScale = scale, sceneSamples = s;
	if (!device) return;
	if (offscreen || swapchain) RecreateSwapchain ();
}

void Context::SetRenderScale (float scale)
{
	scale = std::clamp (scale, 0.25f, 2.0f);
	if (scale == renderScale) return;
	renderScale = scale;
	swapchainDirty = true; // (the scene images at the next frame)
}

bool Context::RecreateSwapchain ()
{
	WaitIdle ();
	DestroySwapchain ();
	swapchainDirty = false;
	return CreateSwapchain ();
}

// ======================================================================
// Frames

void ImageBarrier (VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
	VkImageLayout from, VkImageLayout to,
	VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
	VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
{
	VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
	b.srcStageMask = srcStage;
	b.srcAccessMask = srcAccess;
	b.dstStageMask = dstStage;
	b.dstAccessMask = dstAccess;
	b.oldLayout = from;
	b.newLayout = to;
	b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	b.image = image;
	b.subresourceRange = { aspect, 0, VK_REMAINING_MIP_LEVELS, 0, 1 };
	VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dep.imageMemoryBarrierCount = 1;
	dep.pImageMemoryBarriers = &b;
	vkCmdPipelineBarrier2 (cmd, &dep);
}

VkCommandBuffer Context::Rec ()
{
	Frame &f = frames[frameIndex];
	if (!recording) {
		auto t0 = std::chrono::steady_clock::now ();
		vkWaitForFences (device, 1, &f.inFlight, VK_TRUE, UINT64_MAX);
		AddWait (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count ());
		FlushDeferred (frameIndex, 1.5);
		FinishUploads (UPLOADS_MAX);
		f.transientUsed = 0;
		f.transientChunk = 0;
		vkResetCommandBuffer (f.cmd, 0);
		VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
		bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		VK_CHECK(vkBeginCommandBuffer (f.cmd, &bi));
		recording = true;
		if (profiling) {
			ReadTimestamps (f);
			vkCmdResetQueryPool (f.cmd, f.queries, 0, MAX_MARKS);
			vkCmdWriteTimestamp2 (f.cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, f.queries, 0); // (from here to the frame's first mark: surfaces drawn before it)
			f.marks.push_back ("recording");
		}
		bbState = BB_NONE;
	}
	return f.cmd;
}

bool Context::BeginFrame ()
{
	if (inFrame) return true;
	if ((!offscreen && !swapchain) || swapchainDirty) {
		if (!RecreateSwapchain ()) return false;
	}
	Rec ();
	Frame &f = frames[frameIndex];
	if (offscreen) {
		imageIndex = frameIndex;
		inFrame = true;
		bbState = BB_NONE;
		return true;
	}
	auto ta = std::chrono::steady_clock::now ();
	VkResult res = vkAcquireNextImageKHR (device, swapchain, UINT64_MAX, f.imageAvailable, VK_NULL_HANDLE, &imageIndex);
	const double wa = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - ta).count ();
	AddWait (wa), acquireWait += wa;
	if (res == VK_ERROR_OUT_OF_DATE_KHR) {
		swapchainDirty = true;
		return false;
	}
	if (res != VK_SUCCESS && res != VK_SUBOPTIMAL_KHR) {
		VK_CHECK(res);
		return false;
	}
	inFrame = true;
	bbState = BB_NONE;
	return true;
}

static bool CpuTimeClock ()
{
	static const bool on = [] { const char *e = getenv ("ORBITER_CPU_CLOCK"); return e && *e == '1'; } ();
	return on;
}

double Context::WaitTotal () const
{
	return CpuTimeClock () ? 0.0 : waitTotal;
}

double Context::SectionMs ()
{
#ifdef __linux__
	if (CpuTimeClock ()) {
		timespec t;
		clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);
		return t.tv_sec * 1e3 + t.tv_nsec * 1e-6;
	}
#endif
	return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now ().time_since_epoch ()).count ();
}

std::string Context::DeviceStamp () const
{
	VkPhysicalDeviceDriverProperties dp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
	VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
	p2.pNext = &dp;
	vkGetPhysicalDeviceProperties2 (physicalDevice, &p2);
	char buf[512];
	snprintf (buf, sizeof (buf), "gpu=\"%s\" driver=\"%s %s\" vulkan=%u.%u.%u",
		p2.properties.deviceName, dp.driverName, dp.driverInfo,
		VK_API_VERSION_MAJOR (p2.properties.apiVersion), VK_API_VERSION_MINOR (p2.properties.apiVersion), VK_API_VERSION_PATCH (p2.properties.apiVersion));
	return buf;
}

void Context::BeginCpuFrame ()
{
	cpuLast = SectionMs (), cpuLastWait = WaitTotal ();
}

void Context::CpuMark (const char *name)
{
	if (!cpuTiming) return;
	double t = SectionMs ();
	cpuMarks.push_back ({ name, std::max (0.0, t - cpuLast - (WaitTotal () - cpuLastWait)) });
	cpuLast = t, cpuLastWait = WaitTotal ();
}

void Context::GpuMark (const char *name)
{
	CpuMark (name);
	if (!profiling) return;
	Frame &f = frames[frameIndex];
	Rec ();
	if (f.marks.size() >= MAX_MARKS) return;
	vkCmdWriteTimestamp2 (f.cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, f.queries, (uint32_t)f.marks.size());
	f.marks.push_back (name);
}

void Context::ReadTimestamps (Frame &f)
{
	// (the frame slot's fence was waited for)
	uint32_t n = (uint32_t)f.marks.size();
	if (n >= 2) {
		uint64_t t[MAX_MARKS];
		if (vkGetQueryPoolResults (device, f.queries, 0, n, sizeof(t), t, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
			lastMarks.clear ();
			lastPace = lastEnd && t[n-1] > lastEnd ? (double)(t[n-1] - lastEnd) * timestampPeriod * 1e-6 : 0.0;
			lastEnd = t[n-1];
			lastMarksSerial = f.serial;
			for (uint32_t i = 1; i < n; i++) {
				double ms = (double)(t[i] - t[i-1]) * timestampPeriod * 1e-6;
				lastMarks.push_back ({ f.marks[i], ms });
				if (!profileLog) continue;
				auto it = std::find_if (profSum.begin(), profSum.end(), [&](auto &p) { return !strcmp (p.first, f.marks[i]); });
				if (it == profSum.end()) profSum.push_back ({ f.marks[i], ms });
				else it->second += ms;
			}
			if (profileLog && ++profFrames == 120) {
				char line[1024];
				int len = snprintf (line, sizeof(line), "VulkanClient: GPU time [ms]:");
				double total = 0.0;
				for (auto &p : profSum) {
					total += p.second / profFrames;
					len += snprintf (line + len, sizeof(line) - len, " %s %.3f", p.first, p.second / profFrames);
					if (len >= (int)sizeof(line)) break;
				}
				if (len < (int)sizeof(line)) snprintf (line + len, sizeof(line) - len, " | total %.3f", total);
				oapiWriteLog (line);
				profSum.clear ();
				profFrames = 0;
			}
		}
	}
	f.marks.clear ();
}

void Context::SetViewportScissor (VkExtent2D ext)
{
	VkCommandBuffer cmd = frames[frameIndex].cmd;
	VkViewport vp{ 0.0f, 0.0f, (float)ext.width, (float)ext.height, 0.0f, 1.0f };
	VkRect2D sc{ {0, 0}, ext };
	vkCmdSetViewport (cmd, 0, 1, &vp);
	vkCmdSetScissor (cmd, 0, 1, &sc);
}

void Context::BindBackbuffer (bool withDepth)
{
	BindMain (false, withDepth);
}

void Context::BindScene (bool withDepth)
{
	BindMain (true, withDepth);
}

void Context::SetSceneRedirect (const Target *color, const Target *depth)
{
	EndTarget ();
	redirect.active = color && depth;
	if (redirect.active) redirect.color = *color, redirect.depth = *depth;
	redirect.cleared = false;
}

void Context::BindMain (bool scene, bool withDepth)
{
	if (!inFrame) return;
	if (scene && redirect.active) {
		if (cur.active && cur.image == redirect.color.image) return;
		EndTarget ();
		VkCommandBuffer cmd = frames[frameIndex].cmd;
		bool clear = !redirect.cleared;
		ImageBarrier (cmd, redirect.color.image, VK_IMAGE_ASPECT_COLOR_BIT,
			clear ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
		ImageBarrier (cmd, redirect.depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
			clear ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
			VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
			VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
			VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
		VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
		color.imageView = redirect.color.view;
		color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		color.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
		color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		color.clearValue.color = {{ 0.0f, 0.0f, 0.0f, 1.0f }};
		VkRenderingAttachmentInfo dep{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
		dep.imageView = redirect.depth.view;
		dep.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
		dep.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
		dep.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		dep.clearValue.depthStencil = { 0.0f, 0 };
		VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
		ri.renderArea = { {0, 0}, redirect.color.extent };
		ri.layerCount = 1;
		ri.colorAttachmentCount = 1;
		ri.pColorAttachments = &color;
		ri.pDepthAttachment = &dep;
		vkCmdBeginRendering (cmd, &ri);
		SetViewportScissor (redirect.color.extent);
		cur = CurrentTarget();
		cur.active = true;
		cur.image = redirect.color.image;
		cur.format = redirect.color.format;
		cur.extent = redirect.color.extent;
		redirect.cleared = true;
		return;
	}
	if (cur.backbuffer && cur.scene == scene && cur.depth == withDepth) return;
	EndTarget ();
	VkCommandBuffer cmd = frames[frameIndex].cmd;

	// The backbuffer and the HDR scene image are cleared on their first use in
	// a frame. The scene image rests in shader-read layout between scopes.
	int colorBit = scene ? BB_SCENE : BB_COLOR;
	bool clearColor = !(bbState & colorBit);
	VkImage image = scene ? sceneColor.image : swapImages[imageIndex];
	VkImageLayout from = clearColor ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
	if (clearColor || scene) {
		ImageBarrier (cmd, image, VK_IMAGE_ASPECT_COLOR_BIT,
			from, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
		bbState |= colorBit;
	}
	VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	color.imageView = scene ? sceneColor.view : swapViews[imageIndex];
	color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	if (scene && sceneColorMS.image) {
		// render multisampled, resolved into the scene image at the end of the scope;
		// the multisampled image stays in attachment layout
		ImageBarrier (cmd, sceneColorMS.image, VK_IMAGE_ASPECT_COLOR_BIT,
			clearColor ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
		color.imageView = sceneColorMS.view;
		color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
		color.resolveImageView = sceneColor.view;
		color.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	}
	color.loadOp = clearColor ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
	color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	color.clearValue.color = {{ 0.0f, 0.0f, 0.0f, 1.0f }};

	VkRenderingAttachmentInfo dep{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	if (withDepth) {
		bool clearDepth = !(bbState & BB_DEPTH);
		if (clearDepth) {
			ImageBarrier (cmd, depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
				VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
				VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
				VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
			bbState |= BB_DEPTH;
		}
		else
			ImageBarrier (cmd, depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
				VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
				VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
				VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
		dep.imageView = depth.view;
		dep.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
		dep.loadOp = clearDepth ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
		dep.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		dep.clearValue.depthStencil = { 0.0f, 0 }; // reversed z: far = 0
	}

	VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
	VkExtent2D ext = scene ? renderExtent : extent;
	ri.renderArea = { {0, 0}, ext };
	ri.layerCount = 1;
	ri.colorAttachmentCount = 1;
	ri.pColorAttachments = &color;
	ri.pDepthAttachment = withDepth ? &dep : nullptr;
	vkCmdBeginRendering (cmd, &ri);
	SetViewportScissor (ext);
	cur = CurrentTarget();
	cur.active = true;
	cur.backbuffer = true;
	cur.scene = scene;
	cur.depth = withDepth;
	cur.image = image;
	cur.format = scene ? sceneFormat : colorFormat;
	cur.extent = ext;
}

void Context::BindSceneWithMask (const Target &extra, const Target *extraMS, bool keepMask)
{
	if (!inFrame || redirect.active) return;
	EndTarget ();
	VkCommandBuffer cmd = frames[frameIndex].cmd;
	const VkPipelineStageFlags2 DS = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
	const VkAccessFlags2 CA = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
	ImageBarrier (cmd, sceneColor.image, VK_IMAGE_ASPECT_COLOR_BIT,
		(bbState & BB_SCENE) ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT,
		VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, CA);
	keepMask = keepMask && !sceneColorMS.image;
	ImageBarrier (cmd, extra.image, VK_IMAGE_ASPECT_COLOR_BIT,
		keepMask ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT,
		VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, CA);
	ImageBarrier (cmd, depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
		VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
		DS, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
		DS, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
	VkRenderingAttachmentInfo color[2]{};
	for (auto &c : color) {
		c.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
		c.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		c.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	}
	color[0].imageView = sceneColor.view;
	color[0].loadOp = (bbState & BB_SCENE) ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
	color[1].imageView = extra.view;
	color[1].loadOp = keepMask ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
	color[1].clearValue.color.float32[0] = maskClear;
	if (sceneColorMS.image) {
		color[0].imageView = sceneColorMS.view;
		color[0].resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
		color[0].resolveImageView = sceneColor.view;
		color[0].resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		if (extraMS) {
			ImageBarrier (cmd, extraMS->image, VK_IMAGE_ASPECT_COLOR_BIT,
				VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
				VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, CA,
				VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, CA);
			color[1].imageView = extraMS->view;
			color[1].resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
			color[1].resolveImageView = extra.view;
			color[1].resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		}
	}
	bbState |= BB_SCENE;
	VkRenderingAttachmentInfo dep{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	dep.imageView = depth.view;
	dep.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
	dep.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	dep.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
	ri.renderArea = { {0, 0}, renderExtent };
	ri.layerCount = 1;
	ri.colorAttachmentCount = 2;
	ri.pColorAttachments = color;
	ri.pDepthAttachment = &dep;
	vkCmdBeginRendering (cmd, &ri);
	SetViewportScissor (renderExtent);
	cur = CurrentTarget();
	cur.active = true;
	cur.scene = true; // (not the plain scene scope: BindScene starts a new one)
	cur.depth = true;
	cur.image = sceneColor.image;
	cur.extra[0] = extra.image;
	cur.format = sceneFormat;
	cur.extent = renderExtent;
}

void Context::BindTarget (const Target &t)
{
	if (cur.active && !cur.backbuffer && cur.image == t.image) return;
	EndTarget ();
	VkCommandBuffer cmd = Rec ();
	// surfaces rest in shader-read layout between rendering scopes
	ImageBarrier (cmd, t.image, VK_IMAGE_ASPECT_COLOR_BIT,
		VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
		VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

	VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	color.imageView = t.view;
	color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
	color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
	color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
	ri.renderArea = { {0, 0}, t.extent };
	ri.layerCount = 1;
	ri.colorAttachmentCount = 1;
	ri.pColorAttachments = &color;
	vkCmdBeginRendering (cmd, &ri);
	SetViewportScissor (t.extent);
	cur = CurrentTarget();
	cur.active = true;
	cur.image = t.image;
	cur.format = t.format;
	cur.extent = t.extent;
}

void Context::CopySceneDepthTo (VkImage dst)
{
	EndTarget ();
	VkCommandBuffer cmd = frames[frameIndex].cmd;
	const VkPipelineStageFlags2 FT = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
	ImageBarrier (cmd, depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
		VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		FT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
	ImageBarrier (cmd, dst, VK_IMAGE_ASPECT_DEPTH_BIT,
		VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
		VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
	VkImageCopy cp{};
	cp.srcSubresource = cp.dstSubresource = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1 };
	cp.extent = { renderExtent.width, renderExtent.height, 1 };
	vkCmdCopyImage (cmd, depth.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &cp);
	ImageBarrier (cmd, depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
		VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
		VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
		FT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
	ImageBarrier (cmd, dst, VK_IMAGE_ASPECT_DEPTH_BIT,
		VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
		VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
		VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
}

void Context::BindTargetsWithDepth (const Target *ts, uint32_t n, const Target &d, const float clearColor[4], bool keepDepth, bool resume)
{
	EndTarget ();
	VkCommandBuffer cmd = Rec ();
	n = std::min (n, 4u);
	VkRenderingAttachmentInfo color[4]{};
	for (uint32_t i = 0; i < n; i++) {
		ImageBarrier (cmd, ts[i].image, VK_IMAGE_ASPECT_COLOR_BIT,
			resume ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
			VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | (resume ? VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT : 0));
		color[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
		color[i].imageView = ts[i].view;
		color[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		color[i].loadOp = resume ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
		color[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		for (int k = 0; k < 4; k++) color[i].clearValue.color.float32[k] = clearColor[k];
	}
	ImageBarrier (cmd, d.image, VK_IMAGE_ASPECT_DEPTH_BIT,
		resume ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
		VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT | (resume ? VK_PIPELINE_STAGE_2_COPY_BIT : 0),
		VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | (resume ? VK_ACCESS_2_TRANSFER_READ_BIT : 0),
		VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
		VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
	VkRenderingAttachmentInfo dep{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	dep.imageView = d.view;
	dep.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
	dep.loadOp = resume ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
	dep.storeOp = keepDepth ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
	dep.clearValue.depthStencil = { 0.0f, 0 }; // reversed z: far = 0
	VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
	ri.renderArea = { {0, 0}, ts[0].extent };
	ri.layerCount = 1;
	ri.colorAttachmentCount = n;
	ri.pColorAttachments = color;
	ri.pDepthAttachment = &dep;
	vkCmdBeginRendering (cmd, &ri);
	SetViewportScissor (ts[0].extent);
	cur = CurrentTarget();
	cur.active = true;
	cur.image = ts[0].image;
	for (uint32_t i = 1; i < n; i++) cur.extra[i-1] = ts[i].image;
	cur.format = ts[0].format;
	cur.extent = ts[0].extent;
}

void Context::BindDepthTarget (const Target &t)
{
	EndTarget ();
	VkCommandBuffer cmd = Rec ();
	ImageBarrier (cmd, t.image, VK_IMAGE_ASPECT_DEPTH_BIT,
		VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
		VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT,
		VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
		VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
	VkRenderingAttachmentInfo dep{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
	dep.imageView = t.view;
	dep.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
	dep.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	dep.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	dep.clearValue.depthStencil = { 1.0f, 0 };
	VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
	ri.renderArea = { {0, 0}, t.extent };
	ri.layerCount = 1;
	ri.pDepthAttachment = &dep;
	vkCmdBeginRendering (cmd, &ri);
	SetViewportScissor (t.extent);
	cur = CurrentTarget();
	cur.active = true;
	cur.depthOnly = true;
	cur.image = t.image;
	cur.format = t.format;
	cur.extent = t.extent;
}

void Context::EndTarget ()
{
	if (!cur.active) return;
	VkCommandBuffer cmd = frames[frameIndex].cmd;
	vkCmdEndRendering (cmd);
	if (cur.scene) {
		ImageBarrier (cmd, cur.image, VK_IMAGE_ASPECT_COLOR_BIT,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
			VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
		for (VkImage x : cur.extra) // (BindSceneWithMask)
			if (x) ImageBarrier (cmd, x, VK_IMAGE_ASPECT_COLOR_BIT,
				VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
				VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	} else if (cur.depthOnly) {
		ImageBarrier (cmd, cur.image, VK_IMAGE_ASPECT_DEPTH_BIT,
			VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
			VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
			VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	} else if (!cur.backbuffer) {
		ImageBarrier (cmd, cur.image, VK_IMAGE_ASPECT_COLOR_BIT,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
			VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_TRANSFER_READ_BIT);
		for (VkImage x : cur.extra)
			if (x) ImageBarrier (cmd, x, VK_IMAGE_ASPECT_COLOR_BIT,
				VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
				VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
				VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_SHADER_READ_BIT);
	}
	cur = CurrentTarget();
}

Context::Transient Context::AllocTransient (VkDeviceSize size)
{
	constexpr VkDeviceSize CHUNK = 4u << 20;
	Rec ();
	Frame &f = frames[frameIndex];
	size = (size + 15) & ~(VkDeviceSize)15;
	while (true) {
		if (f.transientChunk < f.transient.size()) {
			Buffer &b = f.transient[f.transientChunk];
			if (f.transientUsed + size <= b.size) {
				Transient t{ b.buffer, f.transientUsed, (uint8_t*)b.mapped + f.transientUsed };
				f.transientUsed += size;
				return t;
			}
			f.transientChunk++;
			f.transientUsed = 0;
			continue;
		}
		f.transient.push_back (CreateBuffer (std::max (CHUNK, size),
			VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
			VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
			(deviceAddress ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT : 0), true));
	}
}

void Context::UpdateBuffer (VkBuffer dst, VkDeviceSize offset, const void *data, VkDeviceSize size)
{
	if (!size) return;
	Transient src = AllocTransient (size);
	memcpy (src.ptr, data, size);
	CopyInFrame (src.buffer, src.offset, dst, offset, size);
}

Buffer Context::CreateFrameBuffer (const void *data, VkDeviceSize size, VkBufferUsageFlags usage)
{
	Buffer staging = CreateBuffer (size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
	memcpy (staging.mapped, data, size);
	Buffer buf = CreateBuffer (size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
	CopyInFrame (staging.buffer, 0, buf.buffer, 0, size);
	DeferDestroy ([this, staging] () mutable { DestroyBuffer (staging); });
	return buf;
}

void Context::CopyInFrame (VkBuffer src, VkDeviceSize srcOffset, VkBuffer dst, VkDeviceSize offset, VkDeviceSize size)
{
	VkCommandBuffer cmd = Rec ();
	EndTarget (); // transfers are not allowed inside a rendering scope

	VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	mb.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; // (vertex input, ray tracing structure builds and shaders)
	mb.srcAccessMask = 0; // write-after-read: execution dependency only
	mb.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
	mb.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dep.memoryBarrierCount = 1;
	dep.pMemoryBarriers = &mb;
	vkCmdPipelineBarrier2 (cmd, &dep);

	VkBufferCopy region{ srcOffset, offset, size };
	vkCmdCopyBuffer (cmd, src, dst, 1, &region);

	mb.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
	mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
	mb.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	mb.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT | VK_ACCESS_2_SHADER_READ_BIT |
		(rayTracing ? VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR : 0);
	vkCmdPipelineBarrier2 (cmd, &dep);
}

void Context::EndFrame ()
{
	if (!inFrame) { SubmitPending (); return; }
	Frame &f = frames[frameIndex];
	BindBackbuffer (false); // make sure the image was initialised even if nothing was drawn
	EndTarget ();

	Buffer capture;
	if (captureCb) {
		// copy the rendered image into a host buffer before presenting it
		capture = CreateReadbackBuffer ((VkDeviceSize)extent.width * extent.height * 4);
		ImageBarrier (f.cmd, swapImages[imageIndex], VK_IMAGE_ASPECT_COLOR_BIT,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
			VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
		VkBufferImageCopy region{};
		region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
		region.imageExtent = { extent.width, extent.height, 1 };
		vkCmdCopyImageToBuffer (f.cmd, swapImages[imageIndex], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, capture.buffer, 1, &region);
		if (!offscreen)
			ImageBarrier (f.cmd, swapImages[imageIndex], VK_IMAGE_ASPECT_COLOR_BIT,
				VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
				VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
				VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
	} else if (!offscreen) {
		ImageBarrier (f.cmd, swapImages[imageIndex], VK_IMAGE_ASPECT_COLOR_BIT,
			VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
			VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
			VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
	}
	VK_CHECK(vkEndCommandBuffer (f.cmd));
	recording = false;

	std::vector<VkSemaphoreSubmitInfo> waits = std::move (frameWaits);
	frameWaits.clear ();
	if (!offscreen) {
		VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
		wait.semaphore = f.imageAvailable;
		wait.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
		waits.push_back (wait);
	}
	VkSemaphoreSubmitInfo signal[2] = { {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO}, {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO} };
	signal[0].semaphore = frameTimeline;
	signal[0].value = ++frameValue;
	signal[0].stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	signal[1].semaphore = offscreen ? VK_NULL_HANDLE : renderFinished[imageIndex];
	signal[1].stageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT;
	VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
	cbi.commandBuffer = f.cmd;
	VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
	si.waitSemaphoreInfoCount = (uint32_t)waits.size ();
	si.pWaitSemaphoreInfos = waits.data ();
	si.commandBufferInfoCount = 1;
	si.pCommandBufferInfos = &cbi;
	si.signalSemaphoreInfoCount = offscreen ? 1 : 2;
	si.pSignalSemaphoreInfos = signal;
	SendUploads ();
	vkResetFences (device, 1, &f.inFlight);
	VK_CHECK(vkQueueSubmit2 (queue, 1, &si, f.inFlight));

	f.serial = ++frameSerial;
	// (VMA refreshes the driver's heap budgets on a new frame index: every 10 frames)
	if (frameSerial % 10 == 0) vmaSetCurrentFrameIndex (allocator, (uint32_t)(frameSerial / 10));
	if (capture.buffer && captureLater) { // (when this frame's slot comes round again its work is done)
		CaptureFunc cb = std::move (captureCb);
		captureCb = nullptr;
		// (this slot's own list: DeferDestroy takes the frame before for the last one here, and that one is done first)
		f.deferred.push_back ([this, cb, capture, w = extent.width, h = extent.height, fmt = colorFormat] () {
			captures.erase (std::remove_if (captures.begin (), captures.end (), [] (std::future<void> &c) { return c.wait_for (std::chrono::seconds (0)) == std::future_status::ready; }), captures.end ());
			captures.push_back (std::async (std::launch::async, [this, cb, capture, w, h, fmt] () mutable {
				vmaInvalidateAllocation (allocator, capture.alloc, 0, VK_WHOLE_SIZE);
				cb ((const uint8_t*)capture.mapped, w, h, fmt);
				DestroyBuffer (capture);
			}));
		});
	} else if (capture.buffer) {
		auto tc = std::chrono::steady_clock::now ();
		vkWaitForFences (device, 1, &f.inFlight, VK_TRUE, UINT64_MAX);
		AddIdleWait (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - tc).count ());
		vmaInvalidateAllocation (allocator, capture.alloc, 0, VK_WHOLE_SIZE);
		CaptureFunc cb = std::move (captureCb);
		captureCb = nullptr;
		cb ((const uint8_t*)capture.mapped, extent.width, extent.height, colorFormat);
		DestroyBuffer (capture);
	}

	if (offscreen) {
		inFrame = false;
		frameIndex = (frameIndex + 1) % FRAMES_IN_FLIGHT;
		return;
	}
	VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
	pi.waitSemaphoreCount = 1;
	pi.pWaitSemaphores = &renderFinished[imageIndex];
	pi.swapchainCount = 1;
	pi.pSwapchains = &swapchain;
	pi.pImageIndices = &imageIndex;
	auto tp = std::chrono::steady_clock::now ();
	VkResult res = vkQueuePresentKHR (queue, &pi);
	const double wp = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - tp).count (); // (FIFO: blocks on a full queue)
	AddWait (wp), presentWait += wp;
	if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR)
		swapchainDirty = true;

	inFrame = false;
	frameIndex = (frameIndex + 1) % FRAMES_IN_FLIGHT;
}

void Context::SubmitPending ()
{
	if (!recording || inFrame) return;
	Frame &f = frames[frameIndex];
	EndTarget ();
	VK_CHECK(vkEndCommandBuffer (f.cmd));
	recording = false;
	std::vector<VkSemaphoreSubmitInfo> waits = std::move (frameWaits);
	frameWaits.clear ();
	VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
	signal.semaphore = frameTimeline;
	signal.value = ++frameValue;
	signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
	cbi.commandBuffer = f.cmd;
	VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
	si.waitSemaphoreInfoCount = (uint32_t)waits.size ();
	si.pWaitSemaphoreInfos = waits.data ();
	si.commandBufferInfoCount = 1;
	si.pCommandBufferInfos = &cbi;
	si.signalSemaphoreInfoCount = 1;
	si.pSignalSemaphoreInfos = &signal;
	SendUploads ();
	vkResetFences (device, 1, &f.inFlight);
	VK_CHECK(vkQueueSubmit2 (queue, 1, &si, f.inFlight));
	f.serial = frameSerial;
	frameIndex = (frameIndex + 1) % FRAMES_IN_FLIGHT;
}

void Context::WaitBeforeFrame (VkSemaphore timeline, uint64_t value, VkPipelineStageFlags2 stage)
{
	VkSemaphoreSubmitInfo w{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
	w.semaphore = timeline, w.value = value, w.stageMask = stage;
	frameWaits.push_back (w);
}

void Context::Share (VkBufferCreateInfo &bci) const
{
	if (!computeQueue || computeFamily == queueFamily) return;
	bci.sharingMode = VK_SHARING_MODE_CONCURRENT;
	bci.queueFamilyIndexCount = 2, bci.pQueueFamilyIndices = sharedFamilies;
}

void Context::Share (VkImageCreateInfo &ici) const
{
	if (!computeQueue || computeFamily == queueFamily) return;
	ici.sharingMode = VK_SHARING_MODE_CONCURRENT;
	ici.queueFamilyIndexCount = 2, ici.pQueueFamilyIndices = sharedFamilies;
}

void Context::FlushDeferred (uint32_t frame, double ms)
{
	auto &list = frames[frame].deferred;
	if (!list.empty ()) FinishUploads (UPLOADS_MAX, frames[frame].uploads); // (made and dropped between two frames)
	Stats ().deferred += (uint32_t)list.size ();
	// (in the frames only for so long: a ship left behind is some 700 buffers,
	// 5 to 10 ms; the rest, in its order, in the next ones)
	for (auto &fn : list) dying.push_back (std::move (fn));
	list.clear();
	const auto t0 = std::chrono::steady_clock::now ();
	for (size_t n = 0; !dying.empty (); n++) {
		if (ms > 0.0 && dying.size () < 20000 && !(n & 7) && n && std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count () > ms) break;
		auto fn = std::move (dying.front ());
		dying.pop_front ();
		fn ();
	}
}

void Context::DeferDestroy (std::function<void()> fn)
{
	// destroyed when the slot of the last frame that may use the object comes
	// round again, i.e. after its fence has signalled: while recording, the
	// current frame; between frames, the frame submitted last (the current
	// slot is flushed as soon as its recording starts)
	uint32_t slot = recording ? frameIndex : (frameIndex + FRAMES_IN_FLIGHT - 1) % FRAMES_IN_FLIGHT;
	frames[slot].deferred.push_back (std::move (fn));
	frames[slot].uploads = uploadSerial;
}

// ======================================================================
// Resource helpers

Buffer Context::CreateBuffer (VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible, bool shared, Pool pool)
{
	Buffer buf;
	buf.size = size;
	VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
	bci.size = size;
	bci.usage = usage;
	if (shared) Share (bci);
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	if (hostVisible)
		aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
	if (pool != GENERAL && size <= POOL_BLOCK / 4) { // (a large one: from the general blocks or its own)
		std::lock_guard<std::mutex> lk (poolMtx);
		if (!pools[pool]) {
			VmaPoolCreateInfo pci{};
			pci.blockSize = POOL_BLOCK;
			if (vmaFindMemoryTypeIndexForBufferInfo (allocator, &bci, &aci, &pci.memoryTypeIndex) != VK_SUCCESS ||
				vmaCreatePool (allocator, &pci, &pools[pool]) != VK_SUCCESS) pools[pool] = nullptr;
		}
		aci.pool = pools[pool];
	}
	VmaAllocationInfo info{};
	VkResult res = vmaCreateBuffer (allocator, &bci, &aci, &buf.buffer, &buf.alloc, &info);
	if (res != VK_SUCCESS && aci.pool) aci.pool = nullptr, res = vmaCreateBuffer (allocator, &bci, &aci, &buf.buffer, &buf.alloc, &info);
	VK_CHECK(res);
	buf.mapped = info.pMappedData;
	memlog::Add (buf.buffer, size);
	Stats ().bufNew++;
	return buf;
}

// (large: its own memory, all of it given back with it)
static VmaAllocationCreateInfo WithinBudget (bool large)
{
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	aci.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
	aci.flags = VMA_ALLOCATION_CREATE_WITHIN_BUDGET_BIT | (large ? VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT : 0);
	return aci;
}

bool Context::TryBuffer (VkDeviceSize size, VkBufferUsageFlags usage, Buffer &buf)
{
	VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
	bci.size = size, bci.usage = usage;
	const VmaAllocationCreateInfo aci = WithinBudget (size >= (4u << 20));
	Buffer b;
	b.size = size;
	if (vmaCreateBuffer (allocator, &bci, &aci, &b.buffer, &b.alloc, nullptr) != VK_SUCCESS) return false;
	memlog::Add (b.buffer, size);
	Stats ().bufNew++;
	buf = b;
	return true;
}

bool Context::TryImage (const VkImageCreateInfo &ici, VkImageViewType view, VkImageAspectFlags aspect, Image &img)
{
	const VmaAllocationCreateInfo aci = WithinBudget ((uint64_t)ici.extent.width * ici.extent.height * ici.arrayLayers >= 1u << 20);
	Image im;
	if (vmaCreateImage (allocator, &ici, &aci, &im.image, &im.alloc, nullptr) != VK_SUCCESS) return false;
	VkImageViewCreateInfo vci{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
	vci.image = im.image, vci.viewType = view, vci.format = ici.format, vci.subresourceRange = { aspect, 0, ici.mipLevels, 0, ici.arrayLayers };
	if (vkCreateImageView (device, &vci, nullptr, &im.view) != VK_SUCCESS) { vmaDestroyImage (allocator, im.image, im.alloc); return false; }
	img = im;
	return true;
}

Buffer Context::CreateReadbackBuffer (VkDeviceSize size)
{
	// host-cached memory: read by the CPU (write-combined memory, as for
	// uploads, is very slow to read)
	Buffer buf;
	buf.size = size;
	VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
	bci.size = size;
	bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
	VmaAllocationInfo info{};
	VK_CHECK(vmaCreateBuffer (allocator, &bci, &aci, &buf.buffer, &buf.alloc, &info));
	buf.mapped = info.pMappedData;
	return buf;
}

Buffer Context::CreateStagingBuffer (VkDeviceSize size)
{
	Buffer buf;
	buf.size = size;
	VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
	bci.size = size;
	bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
	VmaAllocationCreateInfo aci{};
	aci.usage = VMA_MEMORY_USAGE_AUTO;
	aci.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
	VmaAllocationInfo info{};
	VK_CHECK(vmaCreateBuffer (allocator, &bci, &aci, &buf.buffer, &buf.alloc, &info));
	buf.mapped = info.pMappedData;
	return buf;
}

VkDeviceAddress Context::BufferAddress (VkBuffer buf) const
{
	VkBufferDeviceAddressInfo ai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
	ai.buffer = buf;
	return vkGetBufferDeviceAddress (device, &ai);
}

void Context::DestroyBuffer (Buffer &buf)
{
	memlog::Remove (buf.buffer);
	if (buf.buffer) vmaDestroyBuffer (allocator, buf.buffer, buf.alloc), Stats ().bufFree++;
	buf = Buffer();
}

Buffer Context::CreateDeviceBuffer (const void *data, VkDeviceSize size, VkBufferUsageFlags usage, bool shared)
{
	Buffer staging = CreateBuffer (size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
	memcpy (staging.mapped, data, size);
	Buffer buf = CreateBuffer (size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, shared);
	auto copy = [&](VkCommandBuffer cmd) {
		VkBufferCopy region{ 0, 0, size };
		vkCmdCopyBuffer (cmd, staging.buffer, buf.buffer, 1, &region);
		VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
		mb.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT, mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
		mb.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, mb.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
		VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
		dep.memoryBarrierCount = 1, dep.pMemoryBarriers = &mb;
		vkCmdPipelineBarrier2 (cmd, &dep);
	};
	if (shared) ImmediateSubmit (copy), DestroyBuffer (staging); // (read on the compute queue too: not ordered after this one)
	else Upload (copy, staging, size);
	return buf;
}

void Context::DestroyImage (Image &img)
{
	if (img.view) vkDestroyImageView (device, img.view, nullptr);
	if (img.image) vmaDestroyImage (allocator, img.image, img.alloc);
	img = Image();
}

void Context::ImmediateSubmit (const std::function<void(VkCommandBuffer)> &record)
{
	VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
	cai.commandPool = uploadPool;
	cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	cai.commandBufferCount = 1;
	VkCommandBuffer cmd;
	VK_CHECK(vkAllocateCommandBuffers (device, &cai, &cmd));
	VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
	vkBeginCommandBuffer (cmd, &bi);
	record (cmd);
	vkEndCommandBuffer (cmd);
	VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
	cbi.commandBuffer = cmd;
	VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
	si.commandBufferInfoCount = 1;
	si.pCommandBufferInfos = &cbi;
	SendUploads ();
	VK_CHECK(vkQueueSubmit2 (queue, 1, &si, VK_NULL_HANDLE));
	auto t0 = std::chrono::steady_clock::now ();
	vkQueueWaitIdle (queue);
	AddIdleWait (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count ());
	Stats ().immediate++;
	vkFreeCommandBuffers (device, uploadPool, 1, &cmd);
}

void Context::Upload (const std::function<void(VkCommandBuffer)> &record, Buffer staging, VkDeviceSize size)
{
	// Many together in one submission, sent before the next one of the queue:
	// the kernel driver lets a context have a few submissions on their way (32
	// on amdgpu) and holds the thread that sends one more until the first has
	// run - the frame before, with a ship's meshes and textures sent singly
	if (!batch.cmd) {
		// (what is done given back; the staging memory in flight kept within bounds)
		FinishUploads (UPLOADS_MAX);
		if (!freeUploads.empty ()) batch = std::move (freeUploads.back ()), freeUploads.pop_back ();
		else {
			VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
			cai.commandPool = uploadPool;
			cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
			cai.commandBufferCount = 1;
			VK_CHECK(vkAllocateCommandBuffers (device, &cai, &batch.cmd));
			VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
			VK_CHECK(vkCreateFence (device, &fci, nullptr, &batch.done));
		}
		VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
		bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		VK_CHECK(vkBeginCommandBuffer (batch.cmd, &bi));
	}
	record (batch.cmd);
	batch.staging.push_back (staging), batch.size += size;
	batch.serial = ++uploadSerial;
	if (!batch.first) batch.first = batch.serial;
	if (batch.size > UPLOADS_MAX / 8) SendUploads ();
}

void Context::SendUploads ()
{
	if (!batch.cmd) return;
	VK_CHECK(vkEndCommandBuffer (batch.cmd));
	VkCommandBufferSubmitInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
	cbi.commandBuffer = batch.cmd;
	VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
	si.commandBufferInfoCount = 1;
	si.pCommandBufferInfos = &cbi;
	VK_CHECK(vkQueueSubmit2 (queue, 1, &si, batch.done));
	uploadBytes += batch.size;
	uploads.push_back (std::move (batch));
	batch = PendingUpload ();
}

void Context::FinishUploads (VkDeviceSize keep, uint64_t upTo)
{
	if (batch.cmd && (!keep || batch.first <= upTo)) SendUploads ();
	while (!uploads.empty ()) {
		PendingUpload &u = uploads.front ();
		if (vkGetFenceStatus (device, u.done) != VK_SUCCESS) {
			if (uploadBytes <= keep && u.first > upTo) return;
			auto t0 = std::chrono::steady_clock::now ();
			vkWaitForFences (device, 1, &u.done, VK_TRUE, UINT64_MAX);
			AddIdleWait (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count ());
		}
		PendingUpload d = std::move (u);
		uploads.pop_front ();
		uploadBytes -= d.size;
		for (Buffer &b : d.staging) DestroyBuffer (b);
		vkResetFences (device, 1, &d.done);
		vkResetCommandBuffer (d.cmd, 0);
		d.staging.clear (), d.size = 0, d.first = 0;
		freeUploads.push_back (std::move (d));
	}
}

void Context::WaitIdle ()
{
	SendUploads ();
	auto t0 = std::chrono::steady_clock::now ();
	vkDeviceWaitIdle (device);
	AddIdleWait (std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now () - t0).count ());
}

bool Context::HeapBudget (uint64_t &usage, uint64_t &budget, int heap) const
{
	usage = budget = 0;
	if (!allocator) return false;
	VmaBudget b[VK_MAX_MEMORY_HEAPS];
	vmaGetHeapBudgets (allocator, b);
	const VkPhysicalDeviceMemoryProperties *mp;
	vmaGetMemoryProperties (allocator, &mp);
	if (heap < 0) {
		// (the largest device-local heap)
		VkDeviceSize best = 0;
		for (uint32_t i = 0; i < mp->memoryHeapCount; i++)
			if ((mp->memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && mp->memoryHeaps[i].size > best)
				best = mp->memoryHeaps[i].size, heap = (int)i;
		if (heap < 0) heap = 0;
	}
	if (heap >= (int)mp->memoryHeapCount) return false;
	usage = b[heap].usage, budget = b[heap].budget;
	return true;
}

void Context::HeapCounts (uint32_t &allocations, uint32_t &blocks, uint64_t &blockBytes, uint64_t &liveBytes) const
{
	allocations = blocks = 0, blockBytes = liveBytes = 0;
	if (!allocator) return;
	VmaBudget b[VK_MAX_MEMORY_HEAPS];
	vmaGetHeapBudgets (allocator, b);
	const VkPhysicalDeviceMemoryProperties *mp;
	vmaGetMemoryProperties (allocator, &mp);
	for (uint32_t i = 0; i < mp->memoryHeapCount; i++)
		allocations += b[i].statistics.allocationCount, blocks += b[i].statistics.blockCount, blockBytes += b[i].statistics.blockBytes, liveBytes += b[i].statistics.allocationBytes;
}

double Context::CpuClock () const
{
	return SectionMs () - WaitTotal ();
}

VkShaderModule Context::CreateShaderModule (const unsigned char *code, size_t size)
{
	VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
	ci.codeSize = size;
	ci.pCode = reinterpret_cast<const uint32_t*>(code);
	VkShaderModule mod = VK_NULL_HANDLE;
	VK_CHECK(vkCreateShaderModule (device, &ci, nullptr, &mod));
	return mod;
}

} // namespace vkc
