// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Vulkan device, swapchain and per-frame resources
// =======================================================================

#ifndef __VKCONTEXT_H
#define __VKCONTEXT_H

#include <vulkan/vulkan.h>
#include <vk_mem_alloc.h>
#include <atomic>
#include <deque>
#include <functional>
#include <future>
#include <mutex>
#include <string>
#include <vector>

struct SDL_Window;

namespace vkc {

	void Check (VkResult res, const char *what);
	/// the memory heaps' use, to the log
	void LogHeaps ();
#define VK_CHECK(expr) vkc::Check((expr), #expr)
	/// the real time between frames [s], or for image comparisons
	/// (ORBITER_VK_FRAMETIME=<s>) a fixed one: exposure, sky adaptation and
	/// the upscaler's history then do not depend on how fast a variant runs
	double FrameDt (double measured);
	/// the scene's light pre-exposed (camera exposure plan M3): light is in
	/// physical units throughout (Doc/VulkanExposure.md), stored as P
	/// times its value in 16-bit floats (Scene::preExp); off with
	/// ORBITER_VK_SCENE32=1, which keeps it as it is in 32-bit floats (a
	/// reference for comparisons)
	bool PreExposed ();
	/// the scene image's and its histories' format: 16-bit float, 32-bit with
	/// the light not pre-exposed (its range: about 60 stops in a frame)
	VkFormat HdrFormat ();

	/// a fixed frame time (ORBITER_VK_FRAMETIME: tests, pictures): work is not
	/// spread over frames by the time it takes, every run is the same
	bool FixedFrames ();

	constexpr uint32_t FRAMES_IN_FLIGHT = 2;

	/// a count that worker threads add to as well (the cities far off, the ships' walls make buffers there)
	template<class T> struct Count {
		std::atomic<T> n{ 0 };
		Count () = default;
		Count (const Count &c): n (c.n.load (std::memory_order_relaxed)) {}
		Count &operator= (const Count &c) { n.store (c.n.load (std::memory_order_relaxed), std::memory_order_relaxed); return *this; }
		operator T () const { return n.load (std::memory_order_relaxed); }
		void operator+= (T d) { n.fetch_add (d, std::memory_order_relaxed); }
		void operator++ (int) { *this += 1; }
	};

	/// Per-frame workload counters for the frame-time log (ORBITER_VK_FRAMETIMES,
	/// "@n"): incremented where the work is done, written and cleared once a
	/// frame (VulkanClient::clbkDisplayFrame). Main thread only, but for the Counts.
	struct FrameStats {
		uint32_t idleWaits = 0;   // the CPU waited for the GPU to go idle (vkDeviceWaitIdle, ImmediateSubmit, captures)
		double idleMs = 0.0;      // [ms] time in them (also in the frame's wait)
		uint32_t immediate = 0;   // ImmediateSubmit calls (each drains the queue)
		Count<uint32_t> bufNew, bufFree, imgNew; // VMA buffers and images made, buffers destroyed
		Count<uint32_t> memNew, memFree; // device memory blocks allocated and freed (VMA)
		Count<uint64_t> memNewBytes;
		uint32_t deferred = 0;    // deferred destroys run
		uint32_t texUploads = 0;  // textures made (uploads)
		uint32_t blas = 0;        // ray tracing bottom-level structures built
		uint64_t blasTris = 0;    // their triangles
		uint32_t wallBuilds = 0;  // break walls made for damaged vessels (VVessel::MakeWalls)
		double wallMs = 0.0;      // [ms] time in them
		uint32_t tilesDrawn = 0, tilesNew = 0, tilesFreed = 0; // terrain tiles (all planets and cloud layers)
		uint32_t meshPlain = 0, meshGpu = 0; // terrain meshes made on the CPU, on the GPU
		uint32_t meshApplied = 0, meshPending = 0; // asynchronous meshes applied this frame, still being made
		uint32_t tileMeshes = 0;  // tiles holding a mesh
		uint64_t tileBytes = 0;   // their vertex buffers [bytes]
		uint32_t tileDraws = 0;   // terrain tile draw calls (main pass)
	};
	FrameStats &Stats ();

	struct Buffer {
		VkBuffer buffer = VK_NULL_HANDLE;
		VmaAllocation alloc = VK_NULL_HANDLE;
		void *mapped = nullptr; // persistently mapped host-visible buffers
		VkDeviceSize size = 0;
	};

	struct Image {
		VkImage image = VK_NULL_HANDLE;
		VkImageView view = VK_NULL_HANDLE;
		VmaAllocation alloc = VK_NULL_HANDLE;
	};

	/// An offscreen colour image that can be rendered to. Between rendering
	/// scopes it is kept in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL.
	struct Target {
		VkImage image = VK_NULL_HANDLE;
		VkImageView view = VK_NULL_HANDLE;
		VkFormat format = VK_FORMAT_UNDEFINED;
		VkExtent2D extent{};
	};

	void ImageBarrier (VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
		VkImageLayout from, VkImageLayout to,
		VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
		VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess);

	class Context {
	public:
		/// offscreen: render into images instead of a window swapchain
		/// (no presentation; the size is set with SetOffscreenExtent)
		bool Init (SDL_Window *window, bool enableValidation, bool offscreen = false);
		void SetOffscreenExtent (uint32_t w, uint32_t h) { offscreenExtent = { w, h }; }
		bool Offscreen () const { return offscreen; }
		void Shutdown ();
		/// Wait for the GPU and run all pending deferred destructions
		void Drain ();

		// Frame control. All GPU work is recorded into the command buffer of
		// the current frame slot, which is opened on demand (Rec), so that
		// offscreen surfaces can be drawn to between frames as well.
		// BeginFrame acquires a swapchain image; it returns false if none
		// could be acquired (e.g. the window is minimised). EndFrame presents
		// the image, or just submits the recorded work if no frame was begun.
		void CopyInFrame (VkBuffer src, VkDeviceSize srcOffset, VkBuffer dst, VkDeviceSize offset, VkDeviceSize size);
		VkCommandBuffer Rec ();
		bool BeginFrame ();
		void EndFrame ();
		void SubmitPending ();
		bool InFrame () const { return inFrame; }
		/// a frame's commands being recorded (Rec)
		bool Recording () const { return recording; }

		// Rendering scopes. Binding a target ends the current scope if it
		// refers to a different target. The backbuffer is cleared on its
		// first use in a frame.
		void BindBackbuffer (bool withDepth);
		/// The HDR colour image the 3D scene is rendered into (with the
		/// backbuffer's depth buffer); kept in shader-read layout between scopes
		void BindScene (bool withDepth);
		/// The scene image (loaded) with a second colour target, cleared to 0
		/// (same size and sample count as the scene; with multisampling,
		/// `extraMS` is drawn to and resolved into `extra`), and the depth
		/// buffer (loaded): effects that also write a mask (plumes, particles)
		/// (keepMask: the mask kept, single-sampled scenes; else cleared)
		void BindSceneWithMask (const Target &extra, const Target *extraMS, bool keepMask = false);
		float maskClear = 0.0f; // (what the mask starts with where it is not kept)
		VkImageView SceneView () const { return sceneColor.view; }
		VkImage SceneImage () const { return sceneColor.image; }
		/// depth buffer of the scene (depth-attachment layout after the scene)
		VkImage DepthImage () const { return depth.image; }
		/// incremented when the swapchain (and the scene image) is recreated
		uint32_t SwapchainGeneration () const { return swapchainGeneration; }
		void BindTarget (const Target &t);
		/// Depth-only target (e.g. a shadow map), cleared to 1. Kept in
		/// shader-read layout between rendering scopes.
		void BindDepthTarget (const Target &t);
		/// Colour targets (up to 4) with their own (single-sample) depth
		/// buffer, all cleared (colours to clearColor); the depth buffer's
		/// contents are discarded afterwards
		/// keepDepth: the depth buffer stored; resume: none cleared, their
		/// contents kept (the colours in shader-read layout, the depth buffer
		/// in transfer-source layout: after CopySceneDepthTo)
		void BindTargetsWithDepth (const Target *colors, uint32_t nColor, const Target &depth, const float clearColor[4], bool keepDepth = false, bool resume = false);
		/// the scene's depth buffer as a target (a prepass may draw into it:
		/// then SceneDepthDrawn, the scene loads what was drawn)
		Target SceneDepthTarget () const { return { depth.image, depth.view, depthFormat, renderExtent }; }
		void SceneDepthDrawn () { bbState |= BB_DEPTH; }
		/// a copy of the scene's depth buffer (depth attachment layout, kept)
		/// into dst (single-sampled, the render size), left in transfer-source
		/// layout; outside rendering scopes
		void CopySceneDepthTo (VkImage dst);
		void EndTarget ();
		/// Redirect the scene target (BindScene) to another colour and depth
		/// target, cleared on first use (environment probe faces); nullptr
		/// ends the redirection. Same formats and sample count as the scene.
		void SetSceneRedirect (const Target *color, const Target *depth);
		bool BoundTo (VkImage image) const { return cur.active && !cur.backbuffer && cur.image == image; }
		VkFormat BoundFormat () const { return cur.format; }
		VkExtent2D BoundExtent () const { return cur.extent; }

		/// Host-visible memory valid for the current frame (vertex/index/uniform data)
		struct Transient { VkBuffer buffer; VkDeviceSize offset; void *ptr; };
		Transient AllocTransient (VkDeviceSize size);

		/// Record an update of a device buffer region used as vertex/index
		/// data, ordered with respect to earlier and later draws
		void UpdateBuffer (VkBuffer dst, VkDeviceSize offset, const void *data, VkDeviceSize size);

		VkCommandBuffer Cmd () { return Rec (); }
		uint32_t FrameIndex () const { return frameIndex; }
		VkExtent2D Extent () const { return extent; }
		/// size of the 3D scene images (the display size times the render
		/// scale, ORBITER_VK_RENDER_SCALE; upscaled in post-processing)
		VkExtent2D RenderExtent () const { return renderExtent; }
		float RenderScale () const { return renderScale; }
		/// Change the render scale (from the next frame: the scene images
		/// are made again, SwapchainGeneration)
		void SetRenderScale (float scale);
		/// Change the render scale and the scene's multisampling at once
		/// (when a session starts, before the scene's pipelines are made)
		void Reconfigure (float scale, int samples);
		/// The largest sample count up to req that the device supports
		VkSampleCountFlagBits SupportedSamples (int req) const;

		// Resource helpers
		/// (shared: also used on the async compute queue, AsyncCompute)
		/// pool: device memory of their own for the buffers that come and go in numbers while
		/// flying. Mixed with everything else, they left the general blocks half empty: flying low
		/// over the Cape these grew from 4.7 to 8.6 GB in 90 s with 5.8 GB in use
		/// (each of one kind of memory, that of its first buffer: host-visible ones and others never share one.
		/// CITYFAR's are made on worker threads)
		enum Pool { GENERAL, TERRAIN, STRUCTURES, CITYFAR, NPOOL };
		Buffer CreateBuffer (VkDeviceSize size, VkBufferUsageFlags usage, bool hostVisible, bool shared = false, Pool pool = GENERAL);
		/// A buffer or image in the device's own memory if there is room for it within the budget.
		/// false: there is not (nothing made): for what can be done without
		bool TryBuffer (VkDeviceSize size, VkBufferUsageFlags usage, Buffer &buf);
		bool TryImage (const VkImageCreateInfo &ici, VkImageViewType view, VkImageAspectFlags aspect, Image &img);
		/// host-visible, cached buffer for reading back GPU results (transfer destination)
		Buffer CreateReadbackBuffer (VkDeviceSize size);
		/// Memory to upload from that is written and read by the CPU at any place (cached), kept by the caller
		/// until the frames that copy from it are done
		Buffer CreateStagingBuffer (VkDeviceSize size);
		void DestroyBuffer (Buffer &buf);
		Buffer CreateDeviceBuffer (const void *data, VkDeviceSize size, VkBufferUsageFlags usage, bool shared = false);
		/// The same, filled by the frame's commands (the queue is not waited
		/// for): for use by what is recorded after it
		Buffer CreateFrameBuffer (const void *data, VkDeviceSize size, VkBufferUsageFlags usage);
		void DestroyImage (Image &img);

		/// Async compute: a queue of another family (or a second one of the
		/// graphics family) for long background work (VK_NULL_HANDLE if the
		/// device has none, or ORBITER_VK_ASYNC_COMPUTE=0). Resources used
		/// on both are created shared (concurrent between the families).
		VkQueue AsyncCompute () const { return computeQueue; }
		uint32_t ComputeFamily () const { return computeFamily; }
		void Share (VkBufferCreateInfo &bci) const;
		void Share (VkImageCreateInfo &ici) const;
		/// A timeline semaphore the graphics queue signals with each frame's
		/// submission: the value of the frame being recorded
		VkSemaphore FrameTimeline () const { return frameTimeline; }
		uint64_t FrameValue () const { return frameValue + 1; }
		/// The next frame's submission waits for a timeline semaphore's value
		/// (the results of async work) before stage
		void WaitBeforeFrame (VkSemaphore timeline, uint64_t value, VkPipelineStageFlags2 stage);

		/// Record and execute a command buffer, waiting for completion (resource uploads)
		void ImmediateSubmit (const std::function<void(VkCommandBuffer)> &record);
		/// Record and submit a copy from a staging buffer without waiting for it: done before
		/// any command submitted later on this queue (record ends with the barrier that makes
		/// the copy visible). Takes the staging buffer (size: its bytes), destroyed when done.
		/// (A ship made in flight has 250 textures and meshes: waited for one by one, 0.35 s)
		void Upload (const std::function<void(VkCommandBuffer)> &record, Buffer staging, VkDeviceSize size);
		/// vkDeviceWaitIdle, counted as a wait on the GPU (the frame-time log)
		void WaitIdle ();
		/// the device memory heaps' use and budget [bytes] (VK_EXT_memory_budget
		/// where the device has it, else VMA's estimate); heap: the device-local
		/// one (-1) or an index. False without an allocator
		bool HeapBudget (uint64_t &usage, uint64_t &budget, int heap = -1) const;
		/// all heaps' live allocations and memory blocks, and the bytes in blocks
		void HeapCounts (uint32_t &allocations, uint32_t &blocks, uint64_t &blockBytes, uint64_t &liveBytes) const;
		/// destroys waiting for the frames in flight
		size_t DeferredPending () const { size_t n = dying.size (); for (auto &f : frames) n += f.deferred.size (); return n; }
		bool MemoryBudgetExt () const { return memoryBudget; }
		/// the number of frames submitted (EndFrame), and that of the frame
		/// whose GPU times LastGpuTimes holds
		uint64_t FrameSerial () const { return frameSerial; }
		uint64_t LastGpuSerial () const { return lastMarksSerial; }
		/// ... and the time from the end of the frame before it to its end [ms]:
		/// what a display would show (the CPU's frames are longer and shorter by turns)
		double LastGpuPace () const { return lastPace; }

		/// Destroy a resource once the GPU no longer uses it
		void DeferDestroy (std::function<void()> fn);

		VkShaderModule CreateShaderModule (const unsigned char *code, size_t size);

		/// GPU time profiling (gpuTiming, set before Init; ORBITER_VK_PROFILE=0
		/// turns it off, =1 also logs averages periodically): records a
		/// timestamp in the current command buffer; the time since the previous
		/// mark is attributed to `name` (a string literal)
		bool gpuTiming = false;
		void GpuMark (const char *name);

		/// The GPU times [ms] of the last frame whose timestamps were read
		/// (profiling; a frame or two behind the one recorded), per mark
		const std::vector<std::pair<const char*, double>> &LastGpuTimes () const { return lastMarks; }
		/// [ms] of that, waited for the swapchain's next image and at the present call (the display)
		void TakeDisplayWait (double &acquire, double &present) { acquire = acquireWait, present = presentWait; acquireWait = presentWait = 0.0; }
		double TakeFenceWait () { double w = fenceWait; fenceWait = 0.0; return w; } // [ms] waited on frames in flight (and the swapchain) since the last call

		/// CPU time per section (the frame-time log, cpuTiming): each
		/// CpuMark ends a section begun at the previous mark or at
		/// BeginCpuFrame, less the time waited on the GPU in it; GpuMark
		/// marks the CPU too, under the same name. CpuAdd adds a section
		/// timed elsewhere (before the frame's render). The list holds the
		/// frame since ClearCpuTimes
		bool cpuTiming = false;
		void BeginCpuFrame ();
		void CpuMark (const char *name);
		void CpuAdd (const char *name, double ms) { if (cpuTiming) cpuMarks.push_back ({ name, ms }); }
		const std::vector<std::pair<const char*, double>> &CpuTimes () const { return cpuMarks; }
		void ClearCpuTimes () { cpuMarks.clear (); }
		double WaitTotal () const; // [ms] all waits on the GPU so far (0 with ORBITER_CPU_CLOCK: they take no CPU time)
		/// the clock of the CPU's sections [ms]: the wall's, with ORBITER_CPU_CLOCK=1 the thread's own CPU
		/// time (CoreStats.h: comparable while other programs take the cores)
		static double SectionMs ();
		/// [ms] a steady clock less the waits on the GPU: differences are CPU time
		double CpuClock () const;
		/// The device for logs: name, driver and its version, as key="value" pairs
		std::string DeviceStamp () const;

		/// Read back the next presented frame. The callback receives the pixels
		/// (4 bytes per pixel in colorFormat, rows top to bottom).
		using CaptureFunc = std::function<void(const uint8_t *pixels, uint32_t w, uint32_t h, VkFormat fmt)>;
		/// later: the callback comes on a thread, once the frame has been drawn (no wait for it)
		void RequestCapture (CaptureFunc cb, bool later = false) { captureCb = std::move (cb), captureLater = later; }

		VkInstance instance = VK_NULL_HANDLE;
		VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
		VkDevice device = VK_NULL_HANDLE;
		VkQueue queue = VK_NULL_HANDLE;
		uint32_t queueFamily = 0;
		VkQueue computeQueue = VK_NULL_HANDLE;
		uint32_t computeFamily = 0;
		uint32_t sharedFamilies[2] = {}; // (concurrent sharing: if the families differ)
		VkSemaphore frameTimeline = VK_NULL_HANDLE;
		uint64_t frameValue = 0;        // signalled by the last frame submitted
		std::vector<VkSemaphoreSubmitInfo> frameWaits;
		VmaAllocator allocator = VK_NULL_HANDLE;
		VkSurfaceKHR surface = VK_NULL_HANDLE;
		VkFormat colorFormat = VK_FORMAT_B8G8R8A8_SRGB;
		VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
		VkFormat sceneFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
		VkSampleCountFlagBits sceneSamples = VK_SAMPLE_COUNT_1_BIT; ///< multisampling of scene pipelines
		VkPhysicalDeviceProperties deviceProps{};
		VkPhysicalDeviceFeatures deviceFeatures{};
		uint32_t swapchainImageCount = 0;

		/// Hardware ray queries (acceleration structures, buffer device
		/// addresses, bindless sampled images) are enabled; ORBITER_VK_RT=0
		/// leaves them off
		bool rayTracing = false;
		bool deviceAddress = false; // buffer device addresses (ray tracing, tile meshes made on the GPU)
		struct RTFunctions {
			PFN_vkCreateAccelerationStructureKHR createAS = nullptr;
			PFN_vkDestroyAccelerationStructureKHR destroyAS = nullptr;
			PFN_vkGetAccelerationStructureBuildSizesKHR buildSizes = nullptr;
			PFN_vkCmdBuildAccelerationStructuresKHR cmdBuild = nullptr;
			PFN_vkGetAccelerationStructureDeviceAddressKHR asAddress = nullptr;
		} rt;
		/// device address of a buffer (ray tracing)
		VkDeviceAddress BufferAddress (VkBuffer buf) const;

	private:
		bool CreateSwapchain ();
		void DestroySwapchain ();
		bool RecreateSwapchain ();
		void FlushDeferred (uint32_t frame, double ms = 0.0); // (ms: for so long at most; 0: all)
		std::deque<std::function<void()>> dying; // (their frames done: FlushDeferred)
		void SetViewportScissor (VkExtent2D ext);
		void BindMain (bool scene, bool withDepth);

		struct Frame {
			VkCommandPool pool = VK_NULL_HANDLE;
			VkCommandBuffer cmd = VK_NULL_HANDLE;
			VkSemaphore imageAvailable = VK_NULL_HANDLE;
			VkFence inFlight = VK_NULL_HANDLE;
			std::vector<std::function<void()>> deferred;
			std::vector<Buffer> transient;
			size_t transientChunk = 0;
			VkDeviceSize transientUsed = 0;
			VkQueryPool queries = VK_NULL_HANDLE; // timestamps (profiling)
			std::vector<const char*> marks;
			uint64_t uploads = 0; // (Upload's serial when the last of deferred came)
			uint64_t serial = 0;  // FrameSerial of the frame submitted in it
		} frames[FRAMES_IN_FLIGHT];
		uint64_t lastEnd = 0;  // (its last timestamp)
		double lastPace = 0.0;
		uint64_t frameSerial = 0, lastMarksSerial = 0;
		bool memoryBudget = false; // VK_EXT_memory_budget enabled
		static constexpr uint32_t MAX_MARKS = 64;
		bool profiling = false, profileLog = false;
		double fenceWait = 0.0; // [ms]
		double acquireWait = 0.0, presentWait = 0.0; // [ms] (parts of fenceWait)
		double waitTotal = 0.0; // [ms] all waits on the GPU (CpuMark)
		double cpuLast = 0.0, cpuLastWait = 0.0; // [ms] the last CPU mark: steady clock, waitTotal
		std::vector<std::pair<const char*, double>> cpuMarks; // [ms]
		void AddWait (double ms) { fenceWait += ms; waitTotal += ms; }
		void AddIdleWait (double ms) { AddWait (ms); Stats ().idleWaits++; Stats ().idleMs += ms; }
		double timestampPeriod = 1.0; // [ns]
		uint32_t profFrames = 0;
		std::vector<std::pair<const char*, double>> profSum; // [ms], in order of first appearance
		std::vector<std::pair<const char*, double>> lastMarks; // [ms], the last frame read
		void ReadTimestamps (Frame &f);

		struct CurrentTarget {
			bool active = false;
			bool backbuffer = false;
			bool depth = false;
			bool depthOnly = false;
			VkImage extra[3] = {};   // further colour targets (BindTargetsWithDepth)
			bool scene = false;
			VkImage image = VK_NULL_HANDLE;
			VkFormat format = VK_FORMAT_UNDEFINED;
			VkExtent2D extent{};
		} cur;
		enum { BB_NONE = 0, BB_COLOR = 1, BB_DEPTH = 2, BB_SCENE = 4 };
		Image sceneColor;
		Image sceneColorMS; // multisampled scene colour (if multisampling is on)
		uint32_t swapchainGeneration = 0;
		int bbState = BB_NONE;   // backbuffer attachments initialised in this frame
		bool recording = false;
		bool offscreen = false;
		VkExtent2D offscreenExtent{ 1280, 800 };
		std::vector<Image> offImages;

		SDL_Window *window = nullptr;
		VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
		VkSwapchainKHR swapchain = VK_NULL_HANDLE;
		std::vector<VkImage> swapImages;
		std::vector<VkImageView> swapViews;
		std::vector<VkSemaphore> renderFinished; // per swapchain image
		Image depth;
		VkExtent2D extent{};
		VkExtent2D renderExtent{};
		float renderScale = 1.0f;
		struct { Target color, depth; bool active = false, cleared = false; } redirect;
		VkCommandPool uploadPool = VK_NULL_HANDLE;
		VmaPool pools[NPOOL] = {};
		std::mutex poolMtx;                      // (they are made by whichever thread needs one first)
		static constexpr VkDeviceSize POOL_BLOCK = 64ull << 20;
		struct PendingUpload { VkCommandBuffer cmd = VK_NULL_HANDLE; VkFence done = VK_NULL_HANDLE; std::vector<Buffer> staging; VkDeviceSize size = 0; uint64_t first = 0, serial = 0; };
		PendingUpload batch;                     // being recorded (cmd: some are)
		void SendUploads ();                     // submits it
		std::deque<PendingUpload> uploads;       // submitted, oldest first
		std::vector<PendingUpload> freeUploads;  // (command buffers and fences to use again)
		VkDeviceSize uploadBytes = 0;            // staging memory in uploads
		uint64_t uploadSerial = 0;
		static constexpr VkDeviceSize UPLOADS_MAX = 256ull << 20;
		// give back what the GPU is done with; wait for the oldest while more than keep bytes are in flight, and for those up to upTo
		void FinishUploads (VkDeviceSize keep, uint64_t upTo = 0);
		uint32_t frameIndex = 0;
		uint32_t imageIndex = 0;
		bool inFrame = false;
		bool swapchainDirty = false;
		CaptureFunc captureCb;
		bool captureLater = false;
		std::vector<std::future<void>> captures; // (the callbacks running on threads)
	};

} // namespace vkc

#endif // !__VKCONTEXT_H
