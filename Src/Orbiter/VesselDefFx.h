// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// VesselDefFx: the engine look and sound keys of a vessel definition
// (stage 2, the fx lane; Doc/VesselDef.md "Engine look and sound"):
//
//   thrusters[].plume    "auto" | { type, scale, length, brightness, smoke, light }
//   thrusters[].exhausts[].plume   (the same, for one exhaust: wins field by field)
//   thrusters[].sound    "auto" | { level, pitch, file }
//   thrusters[].light    "auto" | "none" | { range, colour, intensity, pos, attenuation }
//   thrusters[].gimbal   null | { range, rate, anim }
//   sound                { engine_level, ..., animations: { <anim id>: kind | {kind, level} }, voice }
//
// The keys live in the elements' "extra" bags (VesselDef keeps unknown keys),
// so the core reader needs no change: this file parses, validates and
// writes them. Pure data, like VesselDef.
// =======================================================================

#ifndef __VESSELDEFFX_H
#define __VESSELDEFFX_H

#include "VesselDef.h"

namespace vdef {
namespace fx {

// the Vulkan client's engine types (Plumes.h PlumeType, in order)
extern const char *const ENGINE_TYPES[10];
// the tune keys of Config/Sound/<class>.cfg (audio::VesselSounds::Tune)
extern const char *const TUNE_KEYS[9];

struct Smoke {
	std::string mode = "auto";       // auto | none | spec
	std::optional<Vec3> colour;      // (spec) the type's when unset
	std::optional<double> opacity, life, trail;
};

struct Plume {
	bool given = false;              // false: absent or "auto"
	std::string type;                // "" or "auto": inferred
	std::optional<double> scale, length, brightness;
	std::optional<Smoke> smoke;
	std::string light;               // "" (not given), auto, none: the flame's light
};

struct Sound {
	bool given = false;
	double level = 1.0, pitch = 1.0;
	std::string file;                // a recording looped in place of the synthesized roar ("" none)
};

struct Light {
	std::string mode = "auto";       // auto (the client's flame light only) | none (not even that) | spec (a point light too)
	double range = 200.0;            // [m]
	Vec3 colour{1, 1, 1};
	double intensity = 1.0;          // at full thrust
	std::optional<Vec3> pos;         // default: the thruster's
	Vec3 attenuation{1e-3, 0, 2e-3};
};

struct Gimbal {
	bool given = false;
	double range = 0.0;              // [deg]
	double rate = 30.0;              // [deg/s] (0: at once)
	std::string anim;                // animation id (driven when animations have state; kept)
};

struct ThrusterFx {
	Plume plume;
	std::vector<Plume> exhaustPlumes;  // one per exhaust of the thruster
	Sound sound;
	Light light;
	Gimbal gimbal;
};

struct AnimSound {
	std::string anim;                // animation id
	std::string kind;                // motor | door | gear
	double level = 1.0;
};

struct VesselSound {
	bool given = false;
	std::vector<std::pair<std::string, double>> tune;  // TUNE_KEYS
	std::vector<AnimSound> animations;
	std::string voice;               // an XRSound cfg (beside the def, or under XRSound/)
};

// Read the keys (findings with element paths; unknown subkeys are warnings)
ThrusterFx ParseThruster (const Thruster &t, std::vector<Finding> *findings = nullptr);
VesselSound ParseSound (const VesselDef &def, std::vector<Finding> *findings = nullptr);
Plume ParsePlume (const json &j, const std::string &path, std::vector<Finding> *findings = nullptr);

// Check every fx key of the definition (called by vdef::Validate)
void Validate (const VesselDef &def, std::vector<Finding> &findings);

// As JSON, for the writer and the exporter ("auto" when nothing is set)
json PlumeJson (const Plume &p);
json SoundJson (const Sound &s);
json LightJson (const Light &l);
json GimbalJson (const Gimbal &g);
json VesselSoundJson (const VesselSound &s);

} // namespace fx
} // namespace vdef

#endif // !__VESSELDEFFX_H
