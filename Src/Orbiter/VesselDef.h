// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// VesselDef: a vessel definition (Vessels/<Class>/vessel.def), format 1.
//
// Parse -> validate -> write canonical JSON. Pure data: no Orbiter
// dependency, usable without a running simulation (tools, editor, tests).
// The schema is described in Doc/VesselDef.md.
//
// Every element carries a stable string id; findings name the element by
// a path such as "thrusters/main" so a UI can select it. Keys the reader
// does not know are kept (each object's "extra" bag) and written back.
//
// Include this header only from the vessel-definition sources: it pulls
// in the vendored nlohmann/json.
// =======================================================================

#ifndef __VESSELDEF_H
#define __VESSELDEF_H

#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <cstdint>
#include <functional>
#include "nlohmann/json.hpp"

namespace vdef {

using json = nlohmann::ordered_json;
using Vec3 = std::array<double, 3>;
using Vec4 = std::array<double, 4>;

constexpr int FORMAT_VERSION = 1;  // the newest format this build reads and writes

// ---------------------------------------------------------------------
// Findings of the parser and the validator

struct Finding {
	enum Level { ERROR, WARNING, INFO } level;
	std::string path;     // element path: "thrusters/main", "parts/core/mass", "" (the file)
	std::string message;
};
std::string ToString (const Finding &f);
bool HasErrors (const std::vector<Finding> &f);

// ---------------------------------------------------------------------
// Elements

struct Meta {
	std::string title, description, author, thumbnail;
	std::vector<std::string> tags;
	bool focusable = true;
	json extra = json::object();
};

// [parts] An attachment node of a part (its own frame: it moves with the part)
struct Node {
	std::string id;
	Vec3 pos{};
	Vec3 dir{0, 0, 1};               // out of the part
	std::optional<Vec3> up;          // the node's "up", perpendicular to dir (roll)
	std::optional<double> size;      // [m] (the editor's; a joint's size)
	json extra = json::object();
};

// [parts] A part's joint to its parent (structure, damage)
struct PartStructure {
	std::optional<double> strength;  // [N] the joint's strength (fixed; default: from the design load cases)
	std::optional<double> loadFactor;// [g] design load factor of the joint (default: the class's)
	std::optional<double> maxTemp;   // [K] the part fails this hot (default: the class's)
	bool leaf = false;               // nothing hangs from it
	json extra = json::object();
	bool Empty () const { return !strength && !loadFactor && !maxTemp && !leaf && extra.empty(); }
};

// [parts] A part's extra drag (a drag element at its ref, lost with it)
struct PartDrag {
	double cw = 0.0, area = 0.0;     // drag coefficient, reference area [m^2]: factor cw * area
	std::optional<Vec3> ref;         // the part's frame (default: its centre of gravity)
	json extra = json::object();
};

struct Part {
	std::string id;
	std::string parent;              // "" for the root part ("attach.to" when written as attach)
	std::string attachNode;          // [parts] the node of the parent it is attached at ("" none)
	std::string attachAt;            // [parts] its own node there ("" none)
	bool attachObj = false;          // [parts] given as "attach" (written so)
	std::string mesh;                // mesh file name (Meshes/<mesh>.msh, or beside the def)
	Vec3 pos{};                      // mesh offset (design frame) [m]
	Vec3 rot{};                      // [parts] rotation [deg]: about x, then y, then z (the design frame's axes)
	double scale = 1.0;              // [parts] uniform scale (> 0)
	std::string mirrorOf;            // [parts] the mirror image (in x = 0) of this part ("" none): its mesh, transform, mass, nodes ... mirrored
	std::vector<Node> nodes;         // [parts] (the part's frame)
	std::string visibility = "external"; // external | cockpit | vc | always | never (+ "+extpass")
	double mass = 0.0;               // dry mass [kg]
	std::optional<Vec3> cg;          // the part's centre of gravity, in the part's frame [m]; default its origin ([0,0,0]; with "auto" inertia, the hulls' centroid)
	std::optional<Vec3> inertia;     // principal moments per unit mass about cg [m^2] (the part's axes)
	bool inertiaAuto = false;        // [parts] "inertia": "auto": from its collision hulls as solids (and the cg, when not given)
	std::string collision = "auto";  // [parts] auto (from the mesh) | none | hulls (given)
	std::vector<std::vector<Vec3>> hulls; // [parts] collision "hulls": point sets (the part's frame), each made convex
	std::optional<PartDrag> drag;    // [parts] none: "auto" (the vessel's body aero only)
	PartStructure structure;         // [parts]
	std::vector<std::string> given;  // [parts] the keys the file gave (a mirror part may give only id, mirrorOf, attach/parent)
	json attachExtra = json::object(), collisionExtra = json::object(); // [parts] (their unknown keys)
	json extra = json::object();
};

// [parts] A part's placement: a point p of its frame (its mesh) is at
// pos + lin p in the design frame; lin = rot * scale (* the mirror)
using Mat3 = std::array<double, 9>;  // row-major
struct Placement {
	Vec3 pos{};
	Mat3 lin{1, 0, 0, 0, 1, 0, 0, 0, 1};
	Mat3 rot{1, 0, 0, 0, 1, 0, 0, 0, 1}; // (rotation, times the mirror for a mirror part)
	double scale = 1.0;
	bool mirrored = false;
	Vec3 Apply (const Vec3 &p) const;     // a point of the part, design frame
	Vec3 Unapply (const Vec3 &p) const;   // a design-frame point, in the part's frame
	Vec3 ApplyDir (const Vec3 &d) const;  // a direction (rotated, not scaled)
	Vec3 UnapplyDir (const Vec3 &d) const;// [m0] a design-frame direction, in the part's frame
};
Mat3 RotationDeg (const Vec3 &rotDeg);    // Rz * Ry * Rx (x first), Orbiter's sense (as an animation's rotate)
// rot [deg] and scale of a linear map rot * scale (RotationDeg's inverse);
// false if it is not one (mirrored, or not a rotation times a scale)
bool FromLinear (const Mat3 &lin, Vec3 &rotDeg, double &scale);
// The part whose data a part takes: its mirror source, or itself
const Part &DataOf (const struct VesselDef &def, const Part &p);
Placement PlacementOf (const struct VesselDef &def, const Part &p);
// [m0] Which part each element given in a part's frame is on ("part"), by
// element id (the touchdown points by set and point index)
struct ElementParts {
	std::map<std::string, std::string> thrusters, docks, attachments, lights, airfoils, surfaces, dragElements;
	std::string camera;
	std::map<std::pair<std::string, int>, std::string> touchdown; // (set id, point index) -> part
	bool Empty () const { return thrusters.empty() && docks.empty() && attachments.empty() && lights.empty() && airfoils.empty()
		&& surfaces.empty() && dragElements.empty() && camera.empty() && touchdown.empty(); }
};
// The positions and directions given in a part's frame ("part" on touchdown
// points, thrusters with their exhausts, streams and light, docks,
// attachments, lights, airfoils, control surfaces, drag elements and the
// cockpit camera) moved to the design frame, and "part" cleared (the
// runtime's copy: done after the hash). owners: which part each was on.
void ResolvePartFrames (struct VesselDef &def, ElementParts *owners = nullptr);
// [m0] A copy of the definition with its part frames resolved (the editor's figures, marks)
struct VesselDef Resolved (const struct VesselDef &def);

struct Tank {
	std::string id;
	double capacity = 0.0;           // [kg]
	double efficiency = 1.0;
	double initial = 1.0;            // fill fraction at creation
	json extra = json::object();
};

struct Exhaust {                     // a legacy exhaust flame
	double length = 0.0, width = 0.0;// [m]
	std::optional<Vec3> pos;         // default: the thruster's
	std::optional<Vec3> dir;         // exhaust (outflow) direction; default: -thrust dir
	double offset = 0.0;             // longitudinal offset [m]
	double modulate = 0.0;           // random intensity variation 0..1
	std::string texture;             // exhaust texture name ("" default)
	std::string level;               // a channel expression that drives it in place of the thruster's level ("" none)
	json extra = json::object();
};

struct StreamSpec {                  // PARTICLESTREAMSPEC
	double size = 1, rate = 1, v0 = 0, spread = 0, lifetime = 1, growth = 0, atmSlowdown = 0;
	std::string lighting = "emissive";   // emissive | diffuse
	std::string levelMap = "lin";        // flat | lin | sqrt | plin | psqrt
	double lmin = 0, lmax = 1;
	std::string atmMap = "flat";         // flat | plin | plog
	double amin = 0, amax = 1;
	std::string texture;
	json extra = json::object();
};

struct Stream {                      // a particle stream on a thruster
	std::optional<Vec3> pos;         // default: the thruster's
	std::optional<Vec3> dir;
	StreamSpec spec;
	std::string level;               // a channel expression that drives it in place of the thruster's level ("" none)
	json extra = json::object();
};

struct Thruster {
	std::string id;
	std::string part;                // [m0] pos, dir (and its exhausts', streams', light's) in this part's frame ("" the design frame)
	Vec3 pos{}, dir{0, 0, 1};        // design frame; dir is the thrust direction
	double thrust = 0.0;             // vacuum thrust [N]
	double isp = 0.0;                // vacuum Isp [m/s]
	std::optional<double> ispRef;    // Isp at pRef [m/s] (pressure-dependent thrust and Isp)
	double pRef = 101.4e3;           // [Pa]
	double minLevel = 0.0;           // [m2a] the lowest level it runs at once lit (0..1; 0: any)
	std::string tank;                // tank id ("" none)
	std::vector<Exhaust> exhausts;
	std::vector<Stream> streams;
	json extra = json::object();
};

// rcs group names in canonical order (THGROUP_ATT_PITCHUP .. THGROUP_ATT_BACK)
extern const char *const RCS_GROUPS[12];

struct Groups {
	std::vector<std::string> main, retro, hover;
	std::map<std::string, std::vector<std::string>> rcs;          // key: one of RCS_GROUPS
	std::vector<std::pair<std::string, std::vector<std::string>>> user;
	json extra = json::object();
	bool Empty () const { return main.empty() && retro.empty() && hover.empty() && rcs.empty() && user.empty() && extra.empty(); }
};

struct Airfoil {
	std::string id;
	std::string part;                // [m0] ref in this part's frame ("" the design frame)
	std::string orientation = "vertical"; // vertical | horizontal
	Vec3 ref{};
	double chord = 0, area = 0, aspect = 0;
	json model = json::object();     // {"type": ...}; owned by the aero models
	json extra = json::object();
};

struct Surface {                     // an aerodynamic control surface
	std::string id;
	std::string part;                // [m0] ref in this part's frame
	std::string type;                // elevator | rudder | aileron | flap | elevatortrim | ruddertrim
	double area = 0, dcl = 0;
	Vec3 ref{};
	std::string axis = "auto";       // auto | +x | -x | +y | -y
	double delay = 1.0;              // [s] neutral to full deflection
	std::string anim;                // animation id ("" none)
	json extra = json::object();
};

struct DragElement {
	std::string id;
	std::string part;                // [m0] ref in this part's frame
	double factor = 0;
	Vec3 ref{};
	std::string channel;             // what drives it (stage 2); "" none
	double value = 0;                // its fixed value while channels are not available
	json extra = json::object();
};

struct BodyAero {                    // the legacy (no airfoil) aero model and body parameters
	std::optional<Vec4> cw;          // z+, z-, x, y
	std::optional<double> wingAspect, wingEffectiveness;
	std::optional<Vec3> crossSections, rotDrag;
	std::optional<double> pitchMomentScale, yawMomentScale, trimScale;
	json extra = json::object();
	bool Empty () const;
};

struct Aero {
	std::vector<Airfoil> airfoils;
	std::vector<Surface> surfaces;
	std::vector<DragElement> dragElements;
	BodyAero body;
	json extra = json::object();
	bool Empty () const { return airfoils.empty() && surfaces.empty() && dragElements.empty() && body.Empty() && extra.empty(); }
};

struct TouchdownPoint {
	std::string part;                // [parts] pos is in this part's frame ("" the design frame)
	Vec3 pos{};
	double stiffness = 0, damping = 0; // [N/m], [N s/m]
	double mu = 3.0;                 // lateral friction coefficient
	double muLng = 0.0;              // longitudinal friction coefficient (TOUCHDOWNVTX::mu_lng)
	json extra = json::object();
};

struct TouchdownSet {
	std::string id;
	std::string when;                // a channel expression: the first set whose `when` holds is used; "" or "default": the fallback
	std::vector<TouchdownPoint> points;
	std::optional<bool> nosewheelSteering; // while the set is in use
	json extra = json::object();
};

struct Gear {
	std::vector<TouchdownSet> sets;
	std::optional<double> wheelBrake;     // max wheel brake force [N]
	std::optional<bool> nosewheelSteering;
	json extra = json::object();
};

struct Dock {
	std::string id;
	std::string part;                // [m0] pos, dir, rot in this part's frame
	Vec3 pos{}, dir{0, 0, 1}, rot{0, 1, 0};
	bool ids = false;                // instrument docking system transmitter
	std::optional<int> idsChannel;   // 0..639
	std::string requires_;           // a channel expression: the port captures only while it holds ("" always)
	json extra = json::object();
};

struct Attachment {
	std::string id;
	std::string part;                // [m0] pos, dir, rot in this part's frame
	bool toParent = false;           // true: this vessel's point to attach to a parent
	Vec3 pos{}, dir{0, 0, 1}, rot{0, 1, 0};
	std::string tag;                 // Orbiter attachment id string (up to 7 characters)
	bool loose = false;
	json extra = json::object();
};

struct Light {
	std::string id;
	std::string part;                // [m0] pos, dir in this part's frame
	std::string type;                // beacon | point | spot
	Vec3 pos{};
	bool on = true;
	std::string onWhen;              // "on" given as a channel expression ("" none: the fixed `on`)
	// beacon
	std::string shape = "compact";   // compact | diffuse | star
	Vec3 colour{1, 1, 1};
	double size = 1, falloff = 0.5, period = 0, duration = 0, tofs = 0;
	// point, spot
	Vec3 dir{0, 0, 1};
	double range = 100;
	Vec3 attenuation{1e-3, 0, 1e-3};
	double umbra = 30, penumbra = 45; // full cone angles [deg]
	Vec4 diffuse{1, 1, 1, 0}, specular{1, 1, 1, 0}, ambient{0, 0, 0, 0};
	double intensity = 1.0;
	std::string intensityChannel;    // "intensity" given as a channel expression ("" none: the fixed value)
	std::string visibility = "external"; // external | cockpit | always
	json extra = json::object();
};

struct AnimComponent {
	std::string id;                  // optional; needed only as a parent
	std::string part;                // the part whose mesh it moves ("" none: a transform-only component)
	std::vector<int> groups;         // mesh group indices
	std::vector<std::string> groupLabels; // mesh group LABELs (resolved against the part's mesh file)
	std::string type;                // rotate | translate | scale
	Vec3 ref{}, axis{1, 0, 0}, shift{}, scale{1, 1, 1};  // in the part's (mesh) frame
	double angle = 0;                // rotate [deg]
	double range[2] = {0, 1};        // animation states where it runs
	std::string parent;              // component id
	json extra = json::object();
};

struct Animation {
	std::string id;
	double initial = 0;              // state the mesh is modelled in
	std::optional<double> start;     // state at creation (default: initial)
	std::optional<double> duration;  // [s] from 0 to 1: the core runs the animation (actions, ANIM lines)
	bool loop = false;               // "play" runs it round and round (0..1, again from 0)
	std::string sound;               // motor | door | gear | none: the actuator's sound while it moves
	double soundLevel = 1.0;
	std::string legacyKey;           // a module's scenario keyword read as "<key> <state> <speed>" (e.g. GEAR)
	std::vector<AnimComponent> components;
	json extra = json::object();
};

struct Switch {                      // a switch: a value 0..positions-1 the crew sets (switch:<id>)
	std::string id;
	std::string label;
	double initial = 0;
	int positions = 2;
	json extra = json::object();
};

struct State {                       // a value of the vessel's own (state:<id>): set by actions, Lua (stage 3)
	std::string id;
	std::string label;
	std::string type = "number";     // number | int | bool
	double initial = 0;
	bool saved = true;               // written as STATE <id> <v>
	json extra = json::object();
};

struct ActionEffect {                // one thing an action does
	std::string op;                  // toggle | set | play | stop | thrusterGroup | lua
	std::string target;              // animation id (or anim:<id>), switch:<id>, state:<id>; a thruster group; a Lua function
	std::optional<double> value;     // set: the value; thrusterGroup: the level
	std::optional<double> add;       // thrusterGroup: a change of level
	json extra = json::object();
};

struct Action {
	std::string id;
	std::string label;               // for the key sheet and panels
	std::vector<std::string> keys;   // "G", "Ctrl+B" (one or several)
	std::vector<ActionEffect> effects;
	bool doList = false;             // "do" was written as a list
	std::string enabledWhen;         // a channel expression ("" always)
	std::string event;               // the recorder's event type (default ACTION)
	json extra = json::object();
};

struct Cockpit {
	std::optional<Vec3> cameraPos, cameraDir;
	std::string cameraPart;          // [m0] the camera's pos and dir in this part's frame
	json cameraExtra = json::object();
	json extra = json::object();
	bool Empty () const { return !cameraPos && !cameraDir && cameraPart.empty() && cameraExtra.empty() && extra.empty(); }
};

// ---------------------------------------------------------------------
// The definition

struct VesselDef {
	int format = FORMAT_VERSION;
	std::string className;
	Meta meta;
	std::vector<std::string> requires_;
	std::optional<double> size;          // mean radius [m]
	std::optional<double> clipRadius;
	std::optional<Vec3> albedo;
	std::vector<Part> parts;
	std::vector<Tank> tanks;
	std::vector<Thruster> thrusters;
	Groups groups;
	Aero aero;
	Gear gear;
	std::vector<Dock> docks;
	std::vector<Attachment> attachments;
	std::vector<Light> lights;
	std::vector<Animation> animations;
	std::vector<Switch> switches;
	std::vector<State> states;
	std::vector<Action> actions;
	Cockpit cockpit;
	json extra = json::object();     // unknown and deferred top-level keys

	// look-ups by id (nullptr: none)
	const Part *FindPart (const std::string &id) const;
	const Tank *FindTank (const std::string &id) const;
	const Thruster *FindThruster (const std::string &id) const;
	const Animation *FindAnimation (const std::string &id) const;
	const Switch *FindSwitch (const std::string &id) const;
	const Action *FindAction (const std::string &id) const;
};

// Mass properties composed from the parts (parallel-axis theorem; the
// products of inertia the offsets make are dropped: Orbiter's PMI is
// diagonal).
struct MassProps {
	double mass = 0;                 // [kg]
	Vec3 cg{};                       // design frame [m]
	Vec3 pmi{};                      // per unit mass, about cg [m^2]
	Vec3 offdiag{};                  // dropped products (xy, yz, zx) per unit mass [m^2]
	std::vector<Vec3> partCg;        // [parts] each part's centre of gravity (design frame), as def.parts
};
// [parts] "inertia": "auto": a part's solid (its hulls) in its own frame,
// unscaled: centroid and inertia tensor per unit mass about it (row-major).
// False if not known (the part then counts as a point mass at its cg).
using AutoInertia = std::function<bool (const Part &part, Vec3 &centroid, Mat3 &inertia)>;
MassProps ComputeMassProps (const VesselDef &def, const AutoInertia &autoInertia = nullptr);

// Parse a definition (comments are allowed). Returns false on a syntax or
// type error (findings say where); unknown keys go to the extra bags.
bool Parse (const std::string &text, VesselDef &def, std::vector<Finding> &findings);
// [r19] A thruster's tank in a docked member of the stack, "<member>/<tank>" (crossfeed: VesselStack):
// its two names. False: not such a name
bool SplitMemberTank (const std::string &tank, std::string &member, std::string &id);
// [r19] Whether the stack (extra.stack.members) has a member of this id: a member's tank is reachable only then
bool StackHasMember (const VesselDef &def, const std::string &member);
// [r19] (task 6.4) A stack launch: a ship with stack members (extra.stack.members) whose sequence lifts it off - a
// step releases the launch stand ({"release": "stand"}), or lights engines before any step drops anything (separate,
// jettison, or a release of anything but the stand). A Real or Future one (creator's tech::StackLaunch) starts upright
// on the pad, on the stack's tail, whatever the root's wings or wheels. Read from the parsed steps (VesselDefStack.cpp).
// [accfixA] The creator's rule (tech::StackLaunch, TechLevel.h) adds decoupler stages, the ship's kind, the player's launch
// choice and the lift-off thrust's axis; nothing at run time reads either
bool StackLaunch (const VesselDef &def);
// [accfixA] The sequence lifts the ship off, StackLaunch's rule on the steps alone: a step releases the launch stand, or
// lights engines before any step drops anything
bool LiftsOff (const VesselDef &def);
bool ParseFile (const std::string &path, VesselDef &def, std::vector<Finding> &findings);

// Check references, ranges and physical sense. Findings carry element paths.
void Validate (const VesselDef &def, std::vector<Finding> &findings);

// Canonical JSON: keys in schema order, unknown keys after them (sorted),
// short numeric arrays on one line, 2-space indent, LF line ends.
std::string Write (const VesselDef &def);
bool WriteFile (const std::string &path, const VesselDef &def);

// The definition as a JSON document (the canonical key order)
json ToJson (const VesselDef &def);

// 64-bit FNV-1a of the canonical text, as 16 hex digits (scenario DEFHASH)
std::string Hash (const VesselDef &def);
std::string HashText (const std::string &text);

// The canonical writer for any document
std::string Dump (const json &j);

} // namespace vdef

#endif // !__VESSELDEF_H
