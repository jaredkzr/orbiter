// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// The logic of a generic vessel (Doc/VesselDef.md, "Logic"): an optional
// Lua script beside the definition (logic.script) for the behaviour data
// cannot express - autopilots, custom systems, HUD - with the hooks it
// lists, and the state the definition declares (logic.state), saved as
// STATE <id> <value> lines.
//
// One Lua interpreter per vessel, made only if the block names a script
// (the ScriptVessel machinery: an interpreter of LuaInline, the vessel API
// of LuaInterpreter, `vi` the vessel). The script runs in a restricted
// environment unless ORBITER_LOGIC_ACCESS=full (GenericVesselLogic.cpp,
// "Sandbox").
//
// GenericVessel (GenericVessel.cpp) owns one and calls it from its
// callbacks: small calls marked "[logic]". This header is light (no JSON,
// no Lua).

#ifndef __GENERICVESSELLOGIC_H
#define __GENERICVESSELLOGIC_H

#include <map>
#include <memory>
#include <string>
#include "OrbiterAPI.h"

class VESSEL;
namespace vdef { struct VesselDef; }

namespace generic_vessel {

// Named values a logic script reads and writes with channel(name): the
// definition's channels (plan 4.2: anim:<id>, thruster:<id>, group:<name>,
// tank:<id>, switch:<id>, state:<id>, landed, dynp, alt, ...). The logic
// has a built-in source for the names it can resolve itself (see
// GenericVesselLogic.cpp, "Channels"); the vessel's channel registry, when
// there is one, is set with VesselLogic::SetChannelSource and asked first.
class ChannelSource {
public:
	virtual ~ChannelSource () {}
	// true and the value if the channel exists
	virtual bool GetChannel (const std::string &name, double &value) = 0;
	// true if it was set; false if it does not exist or is read-only
	virtual bool SetChannel (const std::string &name, double value) = 0;
};

// The definition's elements by id, as the vessel made them (GenericVessel's
// id -> handle tables). Positions in the definition are in the design
// frame; cg is the shift to Orbiter's vessel frame.
struct LogicIds {
	std::map<std::string, const void*> thrusters, tanks, docks, attachments,
		airfoils, surfaces, beacons, lights;  // handles (beacons: BEACONLIGHTSPEC*, lights: LightEmitter*)
	std::map<std::string, int> anims, meshes; // animation and mesh indices
	double cg[3] = {0, 0, 0};
	template<class M> static void Copy (const M &from, std::map<std::string, const void*> &to)
	{ for (const auto &x : from) to[x.first] = (const void*)x.second; }
	template<class M> static void CopyIdx (const M &from, std::map<std::string, int> &to)
	{ for (const auto &x : from) to[x.first] = (int)x.second; }
};

class VesselLogic {
public:
	// The logic of a definition: nullptr if it has no logic block, or the
	// block is not valid (logged). An interpreter is made only if the block
	// names a script; a script that fails to load leaves the state, without
	// hooks (logged). Called at the end of clbkSetClassCaps: makes the "lua"
	// airfoils, then calls the setclasscaps hook.
	static std::unique_ptr<VesselLogic> Create (VESSEL *v, const vdef::VesselDef &def,
		const std::string &defPath, LogicIds &ids);
	~VesselLogic ();

	// ---- the vessel's callbacks
	void PostCreation ();
	void PreStep (double simt, double simdt, double mjd);
	void PostStep (double simt, double simdt, double mjd);
	int NavProcess (int mode);
	void DrawHUD (int mode, const HUDPAINTSPEC *hps, oapi::Sketchpad *skp);
	void RenderHUD (int mode, const HUDPAINTSPEC *hps, SURFHANDLE hTex);
	int ConsumeBufferedKey (DWORD key, bool down, char *kstate);
	int ConsumeDirectKey (char *kstate);
	void DockEvent (int dock, OBJHANDLE mate);
	int Generic (int msgid, int prm, void *context);
	// STATE lines (declared state), then the script's savestate
	void SaveState (FILEHANDLE scn);
	// true if the line was the logic's: a STATE line of a declared state, or
	// a line the script's loadstate took
	bool LoadStateLine (const char *line);

	// ---- declared state (logic.state), also without a script
	bool HasState (const std::string &id) const;
	bool GetState (const std::string &id, double &value) const;      // number, int, bool (0/1)
	bool SetState (const std::string &id, double value);             // false: unknown id or a string
	bool GetStateText (const std::string &id, std::string &value) const; // any type, as a STATE line writes it

	// ---- channels
	void SetChannelSource (ChannelSource *src) { channels = src; }
	bool GetChannel (const std::string &name, double &value);
	bool SetChannel (const std::string &name, double value);

	bool HasScript () const;
	struct Impl;
private:
	VesselLogic ();
	std::unique_ptr<Impl> d;
	ChannelSource *channels = nullptr;
};

} // namespace generic_vessel

#endif // !__GENERICVESSELLOGIC_H
