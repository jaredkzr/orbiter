// Ship systems host: connects a vessel module to the ship systems engine
// (Src/Systems). It fills the engine's environment from Orbiter each step
// (only while the vessel has the focus), keeps the vessel's mass in step with
// the stores, saves and loads the engine's state as scenario lines, records
// switch changes for playback and answers channels and actions
// (oapiVesselChannel / oapiVesselAction, through the vessel's clbkGeneric).
#pragma once
#include "Orbitersdk.h"
#include "ShipSystems.h"
#include <map>
#include <string>

class SystemsHost {
public:
	explicit SystemsHost (VESSEL4 *vessel);

	// Load the ship's description (a path from Orbiter's root). On failure the
	// error is logged and the host stays inactive: the ship flies without systems.
	bool Load (const char *path);
	bool Active () const { return active; }
	const std::string &LoadError () const { return loadError; }
	osys::ShipSystems &Sys () { return sys; }
	const osys::ShipSystems &Sys () const { return sys; }

	// Before PreStep: a reactor's thrust demand 0..1 (sysenv::ThrustDemand).
	void SetThrustDemand (const std::string &reactor, double demand) { demand_[reactor] = demand; }
	// The vessel lies in a closed bay with walls of this temperature [K]: no sun, no planet. 0: in the open.
	void Enclose (double wallTemp) { wall = wallTemp; }
	// Steps the engine if `run` (else: if the vessel has the focus); then sets its empty mass to
	// dryMass + the stores' mass. Returns true if it stepped.
	bool PreStep (double simt, double simdt, double dryMass);
	bool PreStep (double simt, double simdt, double dryMass, bool run);

	// Scenario. ParseLine takes "SYS ..." lines ("SYS PRESET <name>" starts the
	// ship from a preset); PostCreation then quick-starts a ship whose scenario had
	// no SYS lines (new scenarios fly a running ship).
	bool ParseLine (const char *line);
	void PostCreation ();
	void SaveState (FILEHANDLE scn) const;

	// Pilot inputs (keys, MFD, channels): refused while the crew is incapacitated.
	bool SetControl (const std::string &id, double value);
	bool Toggle (const std::string &id);
	bool QuickStart ();
	bool ColdDark ();
	// A derived control set by the ship itself (e.g. the radiator's real deployment): not a pilot event.
	void SetDerived (const std::string &id, double value);

	bool PlaybackEvent (double simt, const char *type, const char *event);

	// Channels: sys:ctrl:<id> (settable), sys:bus:<id>, sys:load:<id>, sys:rx:<id>, sys:rxcap:<id>,
	// sys:rxflux:<id> (neutron power), sys:rxcore:<id> (integrity), sys:rxcool:<id> (kg/s), sys:rxlimit:<id> (s),
	// sys:rxout:<id>, sys:thrust:<id>, sys:node:<id>, sys:store:<id>, sys:bat:<id>, sys:pO2, sys:pCO2,
	// sys:press, sys:crew, sys:caution, sys:warning, sys:alerts, sys:alert:<code> (0 none, 1 caution,
	// 2 warning), sys:failures, sys:active, sys:env:sun (sunlight on the ship [W/m2]), sys:env:o2 (oxygen's share of the
	// air outside). Actions: quickstart, cold, toggle:<control>.
	bool Channel (const std::string &name, double &value) const;
	bool SetChannel (const std::string &name, double value);
	bool Action (const std::string &name);

	bool CrewLocked () const { return active && sys.Warn().Crew() == osys::CrewStatus::Incapacitated; }
	std::string LockMessage () const;

private:
	void FillEnvironment (osys::Environment &env, double simdt) const;
	void FlushEvents ();

	VESSEL4 *v;
	osys::ShipSystems sys;
	bool active = false;
	bool sawLines = false;
	std::string preset;     // from "SYS PRESET"
	std::string loadError;
	std::map<std::string, double> demand_;
	double wall = 0;
	double sunFlux = 0, airO2 = 0.21; // (at the last step: sys:env:sun [W/m2], sys:env:o2)
};
