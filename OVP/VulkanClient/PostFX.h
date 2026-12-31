// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Post-processing of the HDR scene image: bloom and tone mapping into the
// backbuffer
// =======================================================================

#ifndef __POSTFX_H
#define __POSTFX_H

#include "VkContext.h"
#include <vector>

class PostFX {
public:
	/// the camera set up anew (at another place): the exposure at its target for this many frames, no adapting from what was seen before
	void SnapExposure (int frames) { snapTo = std::max (snapTo, meterCount + frames); }
	bool Init (vkc::Context *ctx);
	void Shutdown ();

	/// Tone-map an HDR image of the scene (the scene image, or the temporal
	/// anti-aliasing output) into the backbuffer (within a frame)
	/// raw: the scene as drawn (its alpha is read by the meter)
	void Apply (VkImageView input, VkExtent2D inputSize, VkImageView raw);
	/// the session's images are gone (the scene closed): the sets made for
	/// them go too; made again for the next session's at its first Apply
	void SessionEnd ();

	float exposure = 1.0f;
	float emitter = 2.5f;        ///< light so bright (log2, scene units) is a source's own, not a lit place (tonemap.frag LocalGain)
	float sourceLit = 0.0f;      ///< how far flames set the exposure (0..1): their bright light held back no more, it had drawn rings in them
	float starView = 0.0f;       ///< a star's disc fills the view (0..1): shown as bright as exposed, not held under white by the local exposure
	/// the lens's point-spread function - the share of all light scattered
	/// (veiling glare: the Lens glare setting; ORBITER_VK_GLARE=share,falloff),
	/// spread over the bloom chain's levels with weights falloff^level (the
	/// wide halo's fall with angle), the rest left in place; each flare
	/// ghost's share of the Sun's light on the screen (ORBITER_VK_FLARE);
	/// the Sun's disc radius [screen heights], for the ghosts
	float glareShare = 0.05f, glareFalloff = 0.7f, ghostShare = 1e-4f;
	bool glareEnv = false; // (ORBITER_VK_GLARE: share and falloff as given, the style's lens not applied)
	float sunDiscR = 0.0f;
	/// the eye's local adaptation (not a camera's): where the light about a
	/// place - the scene as the lens spreads it, the glare chain's level
	/// eyeLevel and coarser (0: the glare itself), normalised - would be shown brighter than
	/// eyeThreshold times white, the place is shown dimmer by that excess
	/// to the power eyeStrength (0: a camera, none; 1: such regions all at
	/// the threshold), at most EYE_MAX_STOPS stops: lit regions at night
	/// keep their detail, the lamps' glare its true size. (The Eye
	/// adaptation setting; ORBITER_VK_EYE=strength,threshold,level)
	float eyeStrength = 0.6f, eyeThreshold = 1.0f;
	int eyeLevel = 0;
	/// The picture style (GfxSettings::pictureStyle): how the scene's light
	/// becomes the picture. Camera: a sensor's linear record - the frame's
	/// mean at 0.104 of white, a shoulder that never reaches white, the full
	/// lens glare. Cinematic: a print - the mean at mid-grey, contrast and
	/// colour about it, white reached, a glow on what is brighter than
	/// white, a fill light in the shadows of sunlit vessels (Scene), night
	/// kept darker than day, a cleaner lens. (ORBITER_VK_LOOK=key,contrast,
	/// saturation,fill,night,glow,subject,white overrides the style's values)
	struct Look {
		float key = 12.5f / 120.0f; ///< the frame's mean shown at this share of white
		float over = 0.0f;          ///< the exposure this many stops over what the light at the place asks for (Exposure.h; 1: a sunlit white near white)
		float contrast = 1.0f;      ///< the print's contrast about mid-grey (1: none)
		float saturation = 1.0f;
		float white = 0.0f;         ///< the shoulder reaches white at this many times white (0: never)
		float fill = 0.0f;          ///< the fill light: a share of the sunlight on a vessel (Scene)
		float nightBias = 0.0f;     ///< the key lower by this many stops per stop the light is below EV100 10
		float litWhite = 0.0f;      ///< lit surfaces in a dark picture shown at most at this share of white, before the print (0: no such rule)
		/// The balanced picture: ship, ground, the planet in the sky and the stars in one exposure
		bool balanced = false;
		float loSlope = 1.0f, hiSlope = 1.0f; ///< the local exposure (tonemap.frag LocalGain): the share of the stops between dark, bright places that is kept (1: off)
		float loMost = 0.0f, hiPivot = 2.0f, hiMost = 0.9f;  ///< ... at most so many stops lighter; bright: from so many stops over mid-grey on, less and less
		float floorLight = 0.0f;    ///< a white surface is shown at least at this share of white, by day in the shade a part of it (Scene::floorLight)
		float nightEV = -8.0f;      ///< the exposure opens no further than this EV100
		float gasEV = -1.0f;        ///< ... in the glowing gas of a reentry than this
		float brightPull = 0.0f;    ///< by night a bright place (a planet in the sky, lit walls) far over white pulls the exposure down by this share of the stops
		float shipNight = 0.0f;     ///< the light at the place shown so many stops darker per stop it is below EV100 10, as nightBias
		float starEV = -99.0f;      ///< the stars are shown as at this EV100 (away from an air lit by day) where the exposure is less
		/// the Milky Way's band and the airglow's line from orbit so many times brighter
		float bandShown = 1.0f, airglowShown = 1.0f;
		/// Earth's sunrises and sunsets fuller than they are: no violet haze, a warm band, warm light, cool shadows (1); with an ordinary evening's haze, orange and red high up and on the clouds (2: a very good evening, 3: a rare one)
		/// (atmosphere.glsl CineAir; 0: as they are; ORBITER_VK_SUNSETS=strength)
		float sunsets = 0.0f;
		float glow = 0.0f;          ///< the highlights' glow: a share of the light above white, spread a few pixels
		float glareScale = 1.0f, glareFalloff = 0.7f, veilScale = 1.0f, ghostScale = 1.0f; ///< the lens: its glare (of the Lens glare setting), the glare's fall over the levels, the Sun's veil (of veilShare)
	} look;
	void SetStyle (int style);
	/// Relativistic view: the scene Doppler shifted per pixel before the
	/// exposure (doppler.frag); off unless set for the frame
	struct Relativity {
		bool on = false;
		float beta[3] = { 0, 0, 0 }; ///< the camera's velocity (view space, units of c)
		float fx = 1.0f, fy = 1.0f;  ///< the projection's focal factors
		float self[4] = { 0, 0, 0, 0 }; ///< the camera's own vessel: centre (view space), radius (0: none)
		VkImageView prepass = VK_NULL_HANDLE; ///< linear view depth in w (the vessel's pixels)
	} rel;
	/// the sun on the screen (texture coordinates of the scene), for the lens flare
	bool sunOnScreen = false;
	float sunUV[2] = { 0.0f, 0.0f };
	bool autoExposure = true;
	/// the exposure (log2) of this frame (VulkanClient::CameraExposure, Exposure.h), and the most the meter may ask for
	float logExposure = 0.0f;
	float maxExposure = 4.0f;
	/// the exposure at the camera's EV floor (maxExposure without the Sun's cap): the print's contrast fades out near it
	float floorExposure = 4.0f;
	/// fraction of the image's samples (the brightest) left out of the
	/// metering: engine flames at night (0: none)
	float meterFlames = 0.0f;
	/// how far the rule for lit surfaces (look.litWhite) holds: outside, by night, near the ground or a ship
	float litNight = 0.0f;
	/// lit surfaces by night this many stops over look.litWhite
	float litOver = 0.0f;
	/// the brightest share of the picture that is taken for lamps, windows and glints there, not for lit surfaces
	float litLamps = 0.0025f;
	/// what is less than this share of all that lamps light (windows, shops) counts less
	float litPart = 0.2f;
	/// in a cockpit: the exposure this frame's displays and cabin lamps were drawn for (Scene::CockpitGain); 0: none
	/// (adapt.comp CabinMean). And the luminance the light falling on the ship can give its inside
	float cabinExp = 0.0f, cabinLit = 0.0f;
	/// the lens's stray light from the Sun (veil.glsl) - its
	/// direction (view space), strength (its irradiance at the lens times
	/// the share scattered, veilShare) and the projection's 1 / x, y factors
	float veilDir[3] = { 0.0f, 0.0f, 1.0f }, veilK = 0.0f, invProj[2] = { 1.0f, 1.0f };
	float veilShare = 0.02f;
	/// the camera's pre-exposure: the scene image holds P times the light (Scene::preExp, M3)
	float preExp = 1.0f;

	/// light drawn for the display only, not metered (PlumeRenderer::Lifted; null: none), and whether there is any in this frame
	void SetLifted (VkImageView view, bool any) { liftedView = view, anyLifted = view && any; }
	/// the exposure snaps to what is asked for (the first frames, and after SnapExposure)
	bool Snapping () const { return meterCount < snapTo; }

	/// the exposure and metered scene luminance (log2), as of the last
	/// completed frame
	void ExposureState (float &logExposure, float &avgLogLum) const;
	/// the exposure (log2) the picture's meter last asked for
	float AskedLogExposure () const { return stateBuf.mapped ? ((const float*)stateBuf.mapped)[4] : 0.0f; }
	/// the meter has seen this place
	bool Metered () const { return meterCount > 3; }

private:
	static constexpr int LEVELS = 6;
	struct Level {
		vkc::Image img;
		VkExtent2D extent{};
		VkDescriptorSet set = VK_NULL_HANDLE;
	};
	void CreateTargets ();
	void DestroyTargets ();
	VkPipeline CreatePipeline (const unsigned char *fs, size_t fsSize, VkFormat fmt, bool additive, VkPipelineLayout layout);
	VkPipeline CreateComputePipeline (const unsigned char *cs, size_t csSize, VkPipelineLayout layout);
	static constexpr uint32_t GRID_X = 40, GRID_Y = 24, GRID_Z = 40; // (localgrid.comp)
	void Meter ();
	VkDescriptorSet AllocSet (VkImageView view);
	void Pass (VkPipeline pipe, VkPipelineLayout layout, VkDescriptorSet src, const void *pc, uint32_t pcSize);

	vkc::Context *ctx = nullptr;
	VkSampler sampler = VK_NULL_HANDLE;
	VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
	VkDescriptorPool pool = VK_NULL_HANDLE;
	VkPipelineLayout layout = VK_NULL_HANDLE;      // one sampler + params
	VkPipelineLayout toneLayout = VK_NULL_HANDLE;  // scene + bloom + params
	VkPipeline downPipe = VK_NULL_HANDLE, upPipe = VK_NULL_HANDLE, tonePipe = VK_NULL_HANDLE;
	VkShaderModule vs = VK_NULL_HANDLE;
	Level levels[LEVELS];
	// relativistic view: the shifted scene, its pass
	vkc::Image relImg;
	VkDescriptorSet relSet = VK_NULL_HANDLE, prepassSet = VK_NULL_HANDLE;
	VkImageView prepassView = VK_NULL_HANDLE;
	VkPipelineLayout dopplerLayout = VK_NULL_HANDLE;
	VkPipeline dopplerPipe = VK_NULL_HANDLE;
	void Doppler (VkImageView &input, VkExtent2D &inputSize);
	// the local exposure's bilateral grid (localgrid.comp)
	void LocalGrid ();
	VkDescriptorSetLayout gridSetLayout = VK_NULL_HANDLE;
	VkPipelineLayout gridLayout = VK_NULL_HANDLE;
	VkPipeline gridPipe = VK_NULL_HANDLE;
	vkc::Image gridImg;
	vkc::Buffer gridBuf;
	VkDescriptorSet gridSet = VK_NULL_HANDLE; // (tone mapping's)
	VkDescriptorSet sceneSet = VK_NULL_HANDLE;
	// descriptor sets of input images (scene image, temporal history)
	struct InputSets { VkImageView view; VkDescriptorSet scene, meter; VkImageView raw; VkDescriptorSet grid; VkImageView lifted; };
	std::vector<InputSets> inputs;
	VkImageView rawView = VK_NULL_HANDLE; // the scene as drawn
	VkImageView liftedView = VK_NULL_HANDLE; bool anyLifted = false;
	void SelectInput (VkImageView view);

	// auto-exposure
	VkDescriptorSetLayout meterSetLayout = VK_NULL_HANDLE; // scene, histogram, state
	VkDescriptorSetLayout stateSetLayout = VK_NULL_HANDLE; // state (tone mapping)
	VkPipelineLayout meterLayout = VK_NULL_HANDLE;
	VkPipeline histPipe = VK_NULL_HANDLE, adaptPipe = VK_NULL_HANDLE;
	vkc::Buffer histBuf, stateBuf;
	VkDescriptorSet gridIn = VK_NULL_HANDLE; // (localgrid.comp's for the input selected)
	VkDescriptorSet meterSet = VK_NULL_HANDLE, stateSet = VK_NULL_HANDLE;
	double lastMeterTime = -1.0;
	double firstMeterTime = -1.0; // (the first meter: the exposure snaps to its target for a moment after it)
	int meterCount = 0, snapTo = 30;
	uint32_t generation = ~0u; // swapchain generation the targets were made for
	uint32_t setsMade = 0;     // sets allocated from the pool since its reset
};

#endif // !__POSTFX_H
