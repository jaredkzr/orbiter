// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// VesselFx: an engine's look and sound declared on its thruster (the fx
// lane of the vessel definition work, stage 2; plan C9):
//
//  - plume: the graphics client's engine type, scale, length, brightness,
//    smoke and flame light per thruster or exhaust (PLUMESPEC), resolved
//    with the class's Config/VK/Plumes rules (a declaration wins; a
//    difference is logged): VESSEL::GetExhaustPlume
//  - sound: level, pitch and an optional recording per thruster, read by
//    audio::VesselSounds; the vessel's tune keys, animation sounds and its
//    XRSound voice cfg (a definition's "sound" block)
//  - light: a point light the thruster's level drives (bound by the core,
//    removed with the thruster)
//  - gimbal: the thrust direction turned by the attitude commands
//
// Vessel holds one VesselFx (Vessel::m_fx, null until something is
// declared). Light on purpose (no JSON): Vessel.cpp includes it.
// =======================================================================

#ifndef __VESSELFX_H
#define __VESSELFX_H

#include "OrbiterAPI.h"
#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>

class Vessel;
class VESSEL;
class LightEmitter;
namespace vdef { struct VesselDef; }

namespace vfx {

struct ThrusterSound { double level = 1.0, pitch = 1.0; std::string file; };

struct ThrusterRec {
	bool hasPlume = false;
	PLUMESPEC plume{};
	bool hasSound = false;
	ThrusterSound sound;
	LightEmitter *light = nullptr;     // (checked against the vessel's list before use)
	double lightIntensity = 1.0;
	COLOUR4 lightCol{1, 1, 1, 0};
	bool hasGimbal = false;
	double range = 0.0, rate = 0.0;    // [rad], [rad/s]
	VECTOR3 nominal{0, 0, 1};          // the thrust direction without deflection
	VECTOR3 defl{0, 0, 0};             // present deflection: perpendicular to nominal, length = angle [rad]
	UINT animPitch = (UINT)-1, animYaw = (UINT)-1; // animations the deflection drives (-1 none)
};

// A gimbal's deflection as pitch and yaw angles [rad]: the yaw axis is the
// vessel's x made perpendicular to the nominal thrust direction (z if the
// thrust is along x); pitch is the turn across both (toward +y for an
// engine along +z), yaw the turn toward +x
void GimbalAngles (const ThrusterRec &r, double &pitch, double &yaw);

struct AnimSound { unsigned anim; int kind; double level; };  // (AUDIO_ANIM_* kinds)

struct SoundDecl {
	std::vector<std::pair<std::string, double>> tune;  // Config/Sound keys
	std::vector<AnimSound> anims;
	std::string voice;                 // XRSound cfg path ("" none)
	std::string source;                // where it was declared (for log lines)
};

class VesselFx {
public:
	std::map<THRUSTER_HANDLE, ThrusterRec> th;
	std::map<const EXHAUSTSPEC*, PLUMESPEC> exh;
	bool hasSound = false;
	SoundDecl sound;
	unsigned soundGen = 0;             // counts SetThrusterSound calls (the audio makes its clusters again)

	static VesselFx *Of (Vessel *v, bool create);
	// (the vessel's, null: none; and whether th is one of its thrusters)
	static VesselFx *Fx (const Vessel *v);
	static bool HasThruster (const Vessel *v, THRUSTER_HANDLE th);

	// (Vessel's hooks)
	void OnDelThruster (Vessel *v, void *ts);
	void OnClearThrusters (Vessel *v);
	void OnDelExhaust (const EXHAUSTSPEC *es);
	void OnClearExhausts ();
	void StepGimbals (Vessel *v, double dt);
	// a level set on a rotation group (THGROUP_TYPE calls: autopilots, keys,
	// API): kept for the gimbals when the group has no thrusters to hold it
	void GroupCommand (Vessel *v, THGROUP_TYPE g, double level, bool singleStep, bool add);
	double cmdLevel[6] = {}, cmdStep[6] = {}; // (PITCHUP .. BANKRIGHT: permanent, this step's)

	// the light still the vessel's (a module may have deleted it)
	static bool LightAlive (const Vessel *v, const LightEmitter *le);
};

void Destroy (VesselFx *&fx);

// ---- for the audio (null: nothing declared)
const ThrusterSound *SoundOf (const Vessel *v, THRUSTER_HANDLE th);
// changes when a thruster's sound is set (0: never)
unsigned SoundGen (const Vessel *v);
const SoundDecl *SoundDeclOf (const Vessel *v);
// a class's voice cfg declared by its definition ("" none; XrConfig reads it in place of XRSound-<class>.cfg)
std::string VoiceCfgOf (const std::string &cls);

// ---- for the generic vessel: apply a definition's engine look and sound
// keys (VesselDefFx) once its thrusters, exhausts and animations exist.
// P maps a design-frame position to the vessel frame (about the CG).
void ApplyDef (VESSEL *v, const vdef::VesselDef &def, const std::map<std::string, THRUSTER_HANDLE> &thrusters,
	const std::map<std::string, UINT> &anims, const std::string &defPath,
	const std::function<VECTOR3 (const std::array<double, 3>&)> &P);

// ---- for the exporter: the keys of a live vessel (declared ones, else the
// Config/VK/Plumes and Config/Sound files' resolved values, else "auto");
// thruster lights move from the lights list onto their thrusters
void ExportFx (const VESSEL *v, vdef::VesselDef &d, std::vector<std::string> &notes);

} // namespace vfx

#endif // !__VESSELFX_H
