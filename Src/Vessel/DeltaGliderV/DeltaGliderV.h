// DeltaGlider V: a near-future nuclear Delta-glider and the first ship flown by
// the ship systems engine (Src/Systems; design docs/superpowers/specs/
// 2026-12-14-deltaglider-v-design.md). Two bimodal reactors heat the main,
// hover and retro engines' hydrogen and make the ship's power; the RCS is
// chemical. It flies on its own hull (DgvHull.h, from the model in
// Utils/VesselKit/DeltaGliderV/blender) with the stock Delta-glider's flight
// numbers. The stock DeltaGlider module is not touched.
#pragma once
#include "Orbitersdk.h"
#include "DgvCameras.h"
#include "DgvWarpDrive.h"
#include "Airlock.h"
#include "PayloadBay.h"
#include "SystemsHost.h"
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

// A door, gear or panel moved by the hydraulics: pos 0 closed/up .. 1 open/down.
struct DgvDoor {
	const char *name = "";     // scenario tag and channel name (dgv:<name>)
	UINT anim = 0;
	double speed = 0.1;        // 1/s
	double pos = 0, target = 0;
	bool Moving () const { return pos != target; }
};

class DgvCockpit;
class DgvFit;
class DgvPayloadWindow;
#include "DgvMove.h"
class DgvGimbalPanel;
class DgvHint;

class DeltaGliderV : public VESSEL4 {
public:
	DeltaGliderV (OBJHANDLE hVessel, int flightmodel);
	~DeltaGliderV ();

	void clbkSetClassCaps (FILEHANDLE cfg) override;
	void clbkLoadStateEx (FILEHANDLE scn, void *status) override;
	void clbkSaveState (FILEHANDLE scn) override;
	void clbkPostCreation () override;
	void clbkVisualCreated (VISHANDLE vis, int refcount) override;
	void clbkVisualDestroyed (VISHANDLE vis, int refcount) override;
	void clbkPreStep (double simt, double simdt, double mjd) override;
	int clbkConsumeBufferedKey (DWORD key, bool down, char *kstate) override;
	int clbkConsumeDirectKey (char *kstate) override;
	bool clbkLoadGenericCockpit () override;
	bool clbkLoadVC (int id) override;
	bool clbkVCMouseEvent (int id, int event, VECTOR3 &p) override;
	void clbkMFDMode (int mfd, int mode) override;
	int clbkGeneric (int msgid, int prm, void *context) override;
	bool clbkPlaybackEvent (double simt, double event_t, const char *event_type, const char *event) override;

	SystemsHost &Host () { return host; }
	void Message (const std::string &text);
	static const int MAX_PASSENGERS = 4;
	static const int SUITS = 2;                         // in the nose airlock's lockers
	int Passengers () const;                            // aboard, besides the pilot: they breathe
	bool Board (int n);                                 // so many aboard from now on (on the ground or docked only)

	// The payload bay (spec 7.2). A payload is a vessel of its own (class DGV_<id>) at the attachment of its first
	// section; what is aboard is saved as PAYLOAD <id> <section> ..., and a scenario's line alone makes the vessels.
	const osys::PayloadBay &Bay () const { return *bay; }
	std::string BayLocked () const;                     // why the load cannot be changed now (empty: it can)
	// the bay loaded like this (a copy of Bay () changed after Begin): payloads that stay or move are the same vessels
	bool LoadBay (const osys::PayloadBay &next);
	// crates and satellites on the ground: set down beside the ship, clear of its wings' way, and taken up again
	// the airlock between cabin and bay: its doors by the switches inner_valve and outer_valve
	const osys::Airlock &Lock () const { return airlock; }
	bool ToggleAirlock (osys::Airlock::Door d);
	double NoseHatch (osys::Airlock::Door d) const { return nose.Pos (d); }
	bool ToggleNose (osys::Airlock::Door d);            // the nose airlock's hatches
	bool ToggleCabinVent ();                            // the cabin's air let out, everybody in it in a suit
	bool SetDown (int item);                            // the bay's item
	struct OnGround { OBJHANDLE h; std::string type; double dist; };
	std::vector<OnGround> Nearby () const;              // those it can take up, the nearest first
	bool TakeUp (OBJHANDLE payload);                    // to the foremost place it fits
	double CentreZ (const osys::PayloadBay &load, double hydrogen) const;   // the centre of mass with this load and so much in the tanks (0..1)
	double MassWith (const osys::PayloadBay &load, double hydrogen) const;  // [kg]
	void PayloadWindow ();                              // opens it, or shuts it
	bool PayloadWindowOpen () const;
	bool ArmCargo (int key, bool on);                   // key 1..4: the payloads from the front, as they were loaded
	bool ReleaseCargo (int key);                        // springs it out of the bay
	bool CargoArmed (int key) const;
	// the cockpit's payload section: one slot is chosen, its payload says what is shown and what the five keys do (PayloadType::lines, keys)
	int CargoSlot () const;                             // 1..4: the pilot's choice, before that the first one loaded
	void ChooseCargo (int key) { cargoSlot = key; }
	const osys::PayloadType *CargoType (int key) const; // nullptr: empty
	std::string CargoText (const std::string &name);    // a line's text (PayloadLine::text)
	bool CargoValue (int key, const std::string &channel, double &v) const;   // "ship:...": the ship's own
	std::string CargoLegend (int key, const osys::PayloadKey &k) const;
	bool CargoFunction (int key, int n);                // its n-th key, from 1
	// The warp drive, while it is aboard (DgvWarpDrive.h): its ring round the ship, its flywheels, its field
	const DgvWarpDrive &Warp () const { return warp; }
	bool HasWarpDrive () const { return WarpItem () >= 0; }
	double WarpEnergy () const;                         // 0..1 in its flywheels
	const char *WarpRefusal (DgvWarpDrive::Order what) { return warp.Refusal (what, WarpShip ()); }   // nullptr: it can now
	bool WarpOrder (DgvWarpDrive::Order what, bool on = true);
	// what keeps the drive's next order from being given, and what puts it right here and now (nullptr: nothing)
	struct WarpLack { std::string why; const char *fix = nullptr; const char *control = nullptr; int door = -1; };
	WarpLack WarpLacks ();
	void WarpMend (const WarpLack &l);
	bool WarpHold (bool on);                            // the ring stops where it is, or goes on
	bool WarpRing ();                                   // one key: unfolds or folds it, stops it on its way, and sends it back
	// ... and its trips (DgvWarpTrip.cpp): one target, where it would take the ship and what it costs there
	OBJHANDLE WarpTarget () const;                      // nullptr: none chosen
	bool SetWarpTarget (const std::string &name);       // a planet or moon of the Solar System
	double ArrivalThrust () const;
	const WARPPLAN &WarpPlan (bool fresh = false);      // from here, a second old or so; why = PLANNING: not there yet. fresh: as of now, at the price of a frame
	static const char *const PLANNING;
	double DeltaVLeft () const;                         // [m/s] the main engines', with the bay's hydrogen
	const char *WarpGoRefusal (bool fresh = false);     // nullptr: it goes now
	bool WarpGo (bool on);                              // sets off, or lets go
	const WARPSTATE &WarpTrip () const { return trip; }
	std::string WarpText (const std::string &what);     // target, distance, left, speed, burn: as shown
	bool WarpPassAhead () const;                        // arrived, and the burn at the lowest point still to come
	OBJHANDLE Payload (int section) const { return slot[section] ? GetAttachmentStatus (slot[section]) : nullptr; }

	// The main engines' gimbals [deg], left and right: pitch (+: pushes the nose up) and yaw (+: to the right), within
	// GIMBAL_MAX of straight aft. Auto: their thrust together goes through the centre of mass; else as set (controls gimbal_*)
	static constexpr double GIMBAL_MAX = 15;
	struct Gimbal { double pitch = 0, yaw = 0; };
	const Gimbal &GimbalAt (int engine) const { return gimbal[engine]; }
	Gimbal GimbalSet (int engine) const;                // as set by hand
	Gimbal GimbalTrue () const;                         // through the centre of mass, with the thrust as it is
	bool GimbalAuto () const;
	bool Vectoring () const;                            // Auto also steers with the thrust
	void SetVectoring (bool on);
	bool Steering () const { return std::max ({fabs (steered.pitch), fabs (steered.yaw), fabs (steered.roll)}) > 0.15; } // (the engines are off their way for it, as far as the dials show)
	void SetGimbalAuto (bool on);                       // (to manual: they stay where they are)
	void SetGimbal (int engine, Gimbal to);
	void HandGimbal (int engine, Gimbal to);            // by hand: with the engines linked, both
	bool gimbalLink = true;                             // (a control moves both engines)
	bool GimbalPower () const { return Powered ("hydraulics"); }
	DgvMoves &Suits () { return suits; }
	const DgvFit &Fittings () const;                    // shades, visors, the pilot's seat
	void Notice (const std::string &text) { Message (text); }
	bool MasterShutdown ();                             // everything off: on the ground or docked only
	class DgvComfort &Comfort ();                       // life in the cabin (the Cabin page of the displays)
	class DgvSafety &Safety ();                         // fuses, access panels, masks, cabin faults
	int CockpitView () const;                           // the page or seat looked from (-1: none of them)

	enum DoorId { GEAR, NOSE, HATCH, RCOVER, RADIATOR, BRAKE, BAY, HOVER, NDOOR };
	DgvDoor door[NDOOR];

	// The pilot's commands (keys, MFD, Lua); refused while the crew is incapacitated.
	bool Command (DoorId d, bool open);

	// The point the aerodynamic moments are taken about (vessel frame): the centre of mass, where the hull's
	// masses and the hydrogen put it (DgvHull.h MASS_*)
	VECTOR3 AeroCentre () const { return aeroCentre; }

	// The control surfaces as the flight computer sets them (FlightControl): each elevon (right, left; trailing
	// edge down +) and the rudders (+: a force to the right), as fractions of their travel; live: right and left
	// elevon, right and left fin (0: broken off)
	struct Surfaces { double elevon[2] = {0, 0}, rudder = 0; double live[4] = {1, 1, 1, 1}; double alphaCmd = 0; bool fbw = false; };
	const Surfaces &Controls () const { return surf; }

	// The clocks: time since the first lift-off [s] (< 0: not yet) and a stopwatch; saved in the scenario (CLOCK)
	double MissionTime () const { return metFrom < 0 ? -1 : (oapiGetSimMJD () - metFrom) * 86400; }
	double Stopwatch () const { return swSum + (swFrom < 0 ? 0 : (oapiGetSimMJD () - swFrom) * 86400); }
	bool StopwatchRuns () const { return swFrom >= 0; }
	void StopwatchStart (bool run) { swSum = Stopwatch (); swFrom = run ? oapiGetSimMJD () : -1; }
	void StopwatchReset () { swSum = 0; if (swFrom >= 0) swFrom = oapiGetSimMJD (); }
	double MainHydrogen () const { return ph_main ? GetPropellantMass (ph_main) / std::max (1.0, GetPropellantMaxMass (ph_main)) : 0; }
	PROPELLANT_HANDLE Tank (bool rcs) const { return rcs ? ph_rcs : ph_main; }
	struct Pod { bool lamp[2] = {false, false}, vent[2] = {false, false}; VECTOR3 aim[2] = {{-0.22, 0.62, 6.10}, {0.22, 0.62, 6.10}}; } pod;   // over the pilot: reading lamps and where they shine, air outlets (left, right)
	bool Blows () const { return Powered ("scrubber"); }       // the cabin's fan
	int program = 0;                                           // the attitude program that was on when the ship was saved (0: none)
	double frost = 0, pane = -1;                               // the windscreen: how far iced over [0..1], its inner pane's temperature [K] (-1: not yet known)
	double HoverLift () const { double f = 0; for (int i = 0; i < 3; i++) if (th_hover[i]) f += hoverMax[i] * GetThrusterIsp (th_hover[i]) / GetThrusterIsp0 (th_hover[i]); return f; } // [N] in this air, all three at full thrust
	double RcsPropellant () const { return ph_rcs ? GetPropellantMass (ph_rcs) / std::max (1.0, GetPropellantMaxMass (ph_rcs)) : 0; }
	bool ToggleRadiator ();

	// The ship's lights by circuit (DgvHull.h LAMP[]); each has its switch and load in systems.json
	enum Circuit { LAND, DOCKING, FLOOD, AREA, CABIN, BAYLAMP, WELL, NCIRCUIT };

	DgvCameras cameras {*this};                                 // the outside cameras
	double MainThrust (int i) const { return GetThrusterLevel (th_main[i]) * GetThrusterMax0 (th_main[i]) / mainMax; }   // of full
	double HoverThrust () const;                        // of full
	double Supplies () const;                           // [days] food, water and oxygen last for those aboard
	const std::vector<HEATPOINTINFO> &Skin () const { return skin; }   // the hull's points: outside, and behind what covers them
	double SkinHottest () const { return skinHottest; }    // [K] of the outside
	double SkinWorst () const { return skinWorst; }        // the nearest to what it stands (1: burns through)
	void GimbalWindow ();                               // the gimbal panel, opened or shut
	bool GimbalWindowOpen () const;
	int CameraMode () const { return cameraMode; }              // the displays' External Viewer page
private:
	int cameraMode = -1;
	void DefineAnimations ();
	void DefineThrusters ();
	void PartsLost (bool any = true);                           // the systems see the parts broken off (any: false if none is)
	void PlumeLook ();                                          // the engines' plume after the air around
	void SetTouchdown (bool gearDown);
	void MoveDoors (double simdt, bool hydraulics);
	void ApplySystems (double simdt, bool stepped);
	void Instruments (bool hudPowered, bool mfdLPowered, bool mfdRPowered);
	bool Powered (const char *load) const;

	static const int SECTIONS = 5;
	std::unique_ptr<osys::PayloadBay> bay;
	ATTACHMENTHANDLE slot[SECTIONS] = {};
	bool bayPending = false;                                    // a scenario's PAYLOAD line: its missing vessels are made in the first step
	void PlaceSlot (const osys::BayItem &item);                 // its attachment where this payload's centre of mass goes
	bool MakePayload (const osys::BayItem &item);
	void ApplyLoad (const osys::PayloadBay &next);
	double EmptyMass () const;                                  // [kg] without propellant and payloads
	double TanksMax () const;                                   // [kg]
	int cargoSlot = 0;                                  // the payload section's, 0: not chosen yet
	std::unique_ptr<DgvPayloadWindow> window;
	Gimbal gimbal[2], gimbalBase[2];                            // as they are; without the steering
	struct { double pitch = 0, yaw = 0, roll = 0; } steer, steered;   // [deg] the engines' steering, asked for and as it is
	bool steering[3] = {false, false, false};                   // (out of the air: a turn about each axis they began)
	void Steer (VECTOR3 &want, double most);
	struct StrutAnim { UINT slide = 0, upper = 0, lower = 0, wheel = 0; } strutAnim[3];
	double strutIn[3] = {0, 0, 0}, strutShown[3] = {0, 0, 0};    // [m] nose, left, right
	void Struts (double simdt);
	double wheelSpin[3] = {0, 0, 0}, wheelTurn[3] = {0, 0, 0};   // [rad/s] + rolling ahead, [turns] 0..1
	void Wheels (double simdt);
	bool gimbalSeen = false;                                    // (loaded: at once where they belong)
	VECTOR3 flameAt[2], flameDir[2];                            // the main engines' exhausts: at the bells' mouths, along the thrust
	UINT anim_gimbalYaw[2], anim_gimbalPitch[2];
	void Gimbals (double simdt, bool hydraulics);
	std::unique_ptr<DgvGimbalPanel> gimbalPanel;
	std::unique_ptr<DgvHint> hint;
	osys::Airlock airlock;
	UINT lockMesh = 0, anim_lockIn = 0, anim_lockOut = 0;
	UINT lockerMesh = 0;                                        // the suit lockers in it (DgvLockerMesh.h)
	DgvMoves suits;
	bool suitsShown = false;
	OBJHANDLE held[5] = {};                                     // the payloads in the bay at the last step, by section
	bool idleThrottle = false;                                  // the pilot has been told why the engines give nothing
	void WhyNoThrust ();
	void BurstBay ();
	UINT noseMesh = 0, anim_noseIn = 0, anim_noseOut = 0;       // the same of the airlock in the nose
	bool noseShown = false;                                     // its inside seen from outside, through the open hatch
	bool lockLit = false, lockSeen = false, lockCabin = false;                     // its lamp's lens; is the chamber's mesh shown outside, drawn as a cabin's inside
	void LockLook (bool force);
	bool airlockSeen = false;                                   // (loaded: its doors at once as they stand)
	osys::Airlock::Air AirlockAir () const;
	void AirlockDoors (double simdt);
	osys::Airlock::Air NoseAir () const;
	bool Docked () const { return DockCount () && DockingStatus (0); }
	void NoseHatches (double simdt);
	void CabinSuits ();
	osys::Airlock nose;                                 // the airlock in the nose: its hatches
	bool noseSeen = false;
	bool PutDown (int section, const VECTOR3 &at);              // (also played back)
	bool PutAboard (OBJHANDLE h, const std::string &type);
	void FeedFromBay (double simdt);                            // the payloads' oxygen, food and hydrogen into the ship's own
	DgvWarpDrive warp;
	bool portShut = false;                                      // (the docking port takes no ship while the ring is out)
	bool broken = false;                                        // a part of the ship has broken off
	int WarpItem () const;                                      // of the bay's items, -1: none
	DgvWarpDrive::Ship WarpShip ();
	void WarpStep (double simdt);
	bool WarpStrip (const std::string &q, double &v);           // (the channels dgv:warp:... of the trip)
	void WarpTripStep (DgvWarpDrive::Orders &o, double simdt);
	std::string warpTarget;                                     // a body's name
	WARPPLAN plan {};
	WARPSTATE trip {};
	double planAt = -1e9, planSimT = -1e30;                     // [s] real time, flight time
	OBJHANDLE planFor = nullptr;
	bool underWay = false;                                      // a step ago
	bool sysRan = false;                                        // its systems have been stepped since it was loaded
	void CheckBay ();                                           // what is no longer attached is no longer aboard

	int modelidx;
	SystemsHost host;
	double dryMass;
	void Hydrogen (double simdt, bool stepped);                 // what the emergency cooling and the dump take from the tank
	void WarpGuard ();                                          // manual reactor control goes back to automatic in fast time
	double metFrom = -1, swFrom = -1, swSum = 0;                // [MJD], [s]
	bool parked = false;                                        // the parking brake as last set
	double demand[2] = {0, 0};   // each reactor's thrust demand this step
	PROPELLANT_HANDLE ph_main = nullptr, ph_rcs = nullptr;
	THRUSTER_HANDLE th_main[2] = {}, th_retro[2] = {}, th_hover[3] = {};
	THRUSTER_HANDLE th_rcs[24] = {};
	int nrcs = 0;
	double mainMax, retroMax, hoverMax[3], rcsMax[24];
	UINT anim_elevator, anim_laileron, anim_raileron, anim_rudder;
	// (the animations' parts: MGROUP_TRANSFORM has no virtual destructor, so each kind is kept by its type)
	std::vector<std::unique_ptr<MGROUP_ROTATE>> rotations;
	std::vector<std::unique_ptr<MGROUP_TRANSLATE>> slides;
	std::vector<std::unique_ptr<UINT[]>> groupLists;
	UINT *Groups (const UINT *g, UINT n);
	VECTOR3 aeroCentre = {0, 0, 0};
	Surfaces surf;
	double alphaErr = 0;                                        // [rad s] the angle of attack missing, summed (FlightControl)
	double alphaRef = 0;                                        // [rad] the angle asked for, as it moves (gear down)
	bool rescue = false;                          // the jets, switched off, straighten a ship that was turning away from the flow
	bool wasFbw = false;                                        // (in the air a step ago)
	double elevonMean = 0;                                      // the elevons' common setting, smoothed over 0.3 s
	void FlightControl (double simdt, bool hydraulics);
	// hover stabilisation: LEVEL (RCS) and HOLD V/S (hover engines); the switches are systems controls (hov_*)
	void HoverControl (double simdt);
	double hovSum = 0, hovLast = 0, hovAir = 1;                 // V/S: the acceleration missing, summed; the level last set; thrust in this air over a vacuum's
	int hovMoved = 0;                                           // (steps in a row someone else moved the hover throttle)
	double levW[3] = {}, levCmd[3] = {}, levOut[3] = {};        // LEVEL: the last turn rates and jets' shares, and the outside moments (air, engines) as shares of the jets'
	bool levRan = false;
	bool hovOn = false, hovFlown = false, levelOn = false, altOn = false;
	double plumeAir = -1;                                       // the air (fraction of sea level) PlumeLook last set
	double hoverIdle = 1e9;                                      // [s] since the hover engines were last asked for thrust
	bool gearDownPoints = true;
	BEACONLIGHTSPEC beacon[5];
	void MakeLights ();
	void Lights (double simdt);                                 // lamps on or off, the bells' heat
	void CabinSound (double dt);
	void SkinTemps ();
	std::vector<HEATPOINTINFO> skin;
	double skinHottest = 285, skinWorst = 0;
	void Frost (double dt);
	double fans = 1, tuned[3] = {-1, -1, -1}, countIn = -1; // the cabin fans' speed [0..1]; as last given to the sound; time to the next count [s]
	unsigned countRng = 1;
	void Glow (bool force);                                     // the lenses', screens' and bells' light on the mesh
	double lampLevel[NCIRCUIT] = {}, lampShown[NCIRCUIT] = {};  // 0 off .. 1 on (a lamp takes a moment)
	std::vector<std::pair<LightEmitter*, int>> lamps;           // the light each lamp throws, its circuit
	double throatT[2];                                            // [K] each main engine's throat (left, right)
	double throatShown[2] = {0, 0};
	bool screensShown = false;
	VISHANDLE visual = nullptr;
	std::unique_ptr<DgvCockpit> cockpit;
	// instruments put away while their power is off
	int hudSaved = -1, mfdSaved[2] = {-1, -1};
	NOTEHANDLE note = nullptr;
	double noteUntil = 0;
	bool lockShown = false;
};
