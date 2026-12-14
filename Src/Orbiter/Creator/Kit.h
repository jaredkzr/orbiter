// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode: the parts kit's catalogue and the kit model (design 5,
// 2.1 to 2.8, milestone M2b).
//
// The catalogue reads the kits under Parts/ (Parts/<Kit>/kit.json and a
// <type>.part file per part type: Doc/PartKit.md): every type with its
// sizes and looks. Nothing in it knows a particular type: a part file the
// format can describe is offered.
//
// The kit model edits a definition (vdef::VesselDef, the only source of
// truth: no separate editor document) as the Build workbench does:
// - a part is made together with the elements it brings (its "makes":
//   propellant in the ship's store of its kind, thrusters, touchdown
//   points, an animation with its action and key, the cockpit camera,
//   lights, a dock); each element carries "from" (the part that made it);
// - its size or look is changed: its values are taken from the new size,
//   what hangs from it is moved with it, and the elements are rebuilt;
// - it is removed with what hangs from it, and its elements with it;
// - fields the author changed are tagged "edited" (a part's in its
//   kit.edited, an element's in its own "edited") and kept through
//   rebuilds until "Back to the kit's values";
// - Save copies the kit's values into the ship (a part that names only its
//   kit type and size is filled in), so a saved ship flies without Parts/;
// - a ship made with an older version of a part type is offered the newer
//   kit's values, never given them silently.
// The wiring rules are listed in Doc/PartKit.md ("Parts in a ship");
// Utils/PartKit/pilotdef.py follows the same rules for the pilot ship.
//
// Pure: no session, no Orbiter dependency (unit tested: Tests/Creator.Kit.cpp).
// =======================================================================

#ifndef __CREATOR_KIT_H
#define __CREATOR_KIT_H

#include "VesselDef.h"
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace creator {
namespace kit {

	using vdef::json;
	using vdef::Vec3;

	// ---- the catalogue -----------------------------------------------------

	struct Size {
		std::string id, title;
		double diameter = 0, length = 0;  // [m] (round parts; 0: not given)
		double burn = 0;                  // [m2a] [s] a solid's burn time (its part file's "burn"; 0: not a solid)
	};

	struct Type {
		std::string kit;                  // "Stock"
		std::string id;                   // the type's id (its file's name): "tank"
		std::string title, category;      // its name and group in the bin
		std::string cls;                  // small | medium | hero (its triangle budget)
		std::string surface;              // host | attach | "" (2.5)
		std::string family;               // engines: the family (kit.json "families")
		bool fictional = false;           // [m2a] the type's or its family's "fictional": its title says so
		double throttleMin = 0, throttleMax = 1; // [m2a] an engine's throttle range (the type's "throttle"; else 0 to 1)
		int version = 0;
		std::vector<std::pair<std::string, std::string>> looks; // (id, title), the first the default; none: one look
		std::vector<Size> sizes;
		json data;                        // the part file as read

		std::string Key () const { return kit + "/" + id; }   // "Stock/tank": what a ship's kit.type names
		const Size *FindSize (const std::string &id) const;
		std::string DefaultLook () const { return looks.empty () ? std::string () : looks.front ().first; }
		bool HasLook (const std::string &look) const;
	};

	struct KitInfo {
		std::string id, title, author;
		int version = 0;
		json data;                        // kit.json as read (families, propellants)
	};

	class Catalogue {
	public:
		/// Read every kit under <root>/Parts (root: the Orbiter folder or the source tree).
		/// A file that cannot be read is left out and named in problems. False: no kit found.
		bool Load (const std::string &root, std::vector<std::string> *problems = nullptr);
		/// A kit's kit.json, and a part file of it (Load uses these; tests too)
		void AddKit (const std::string &kitId, const json &kitJson);
		bool AddType (const std::string &kitId, const json &partFile, std::string *err = nullptr);

		const std::vector<KitInfo> &Kits () const { return kits; }
		const std::vector<Type> &Types () const { return types; }  // by kit, then as the files sort
		const KitInfo *FindKit (const std::string &id) const;
		/// "Stock/tank" (a kit part's kit.type)
		const Type *Find (const std::string &key) const;
		/// A size's entry with the look's values chosen (the keys listed in perLook);
		/// null if the type has no such size. look "": the default look.
		json Entry (const Type &t, const std::string &size, const std::string &look = "") const;
		/// An engine's family (kit.json "families"), or null
		json Family (const Type &t, const json &entry) const;
		/// A propellant's bulk density [kg/m^3] (kit.json "propellants"; 0: not known)
		double Density (const std::string &kitId, const std::string &propellant) const;
		bool Empty () const { return types.empty (); }

	private:
		std::vector<KitInfo> kits;
		std::vector<Type> types;
	};

	// ---- the kit model -----------------------------------------------------

	/// Where a new part goes (2.5)
	struct Attach {
		enum Mode { ROOT, NODE, SURFACE, FREE } mode = ROOT;
		std::string parent;     // NODE, SURFACE (FREE: optional): the part it hangs from
		std::string parentNode; // NODE: the parent's node
		std::string node;       // NODE: its own node ("": the one that faces the parent's); SURFACE: its mount node ("": its first)
		Vec3 pos{};             // SURFACE: the point on the parent (the parent's frame); FREE: the design frame
		Vec3 normal{0, 0, 1};   // SURFACE: the surface's normal there (the parent's frame)
		Vec3 rot{};             // FREE: rot [deg]
		double roll = 0;        // NODE, SURFACE: turned about the node's axis [deg] (R)
	};

	/// A part to make
	struct NewPart {
		std::string type;       // "Stock/tank"
		std::string size;       // "": the type's first size
		std::string look;       // "": the type's default look
		std::string id;         // "": a new id from the type's
		std::string sym;        // a symmetry tag (kit.sym; the editor applies an edit to every part carrying it)
		json params;            // [shapes] a shape's own parameters (null: its starter's, the size)
	};

	/// A kit part (kit.type names a type)
	bool IsKitPart (const vdef::VesselDef &def, const std::string &part);
	/// The kit key of a part ("Stock/tank"; "" none), its size and look
	std::string KitType (const vdef::VesselDef &def, const std::string &part, std::string *size = nullptr, std::string *look = nullptr);

	/// Make a part with its elements. Returns its id ("" and err: not made)
	std::string AddPart (vdef::VesselDef &def, const Catalogue &cat, const NewPart &np, const Attach &at, std::string *err = nullptr);
	/// Another authored size: the size's values (but the fields edited), what hangs from it moved, the elements rebuilt
	bool SetSize (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const std::string &size, std::string *err = nullptr);
	/// Another look (mesh, mass and the propellant the look suggests, as SetSize)
	bool SetLook (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const std::string &look, std::string *err = nullptr);
	/// The next or previous authored size ([ and ]); false at the end of the list
	bool StepSize (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, int step, std::string *err = nullptr);
	/// Remove a part, everything that hangs from it (and their mirror images), and their elements. Returns the ids removed
	std::vector<std::string> RemovePart (vdef::VesselDef &def, const Catalogue &cat, const std::string &part);
	/// The kit's elements made again from the parts (each kit element's edited fields kept),
	/// the main and attitude groups, the fallback touchdown set, the ship's size
	void Rewire (vdef::VesselDef &def, const Catalogue &cat);
	/// The parts hanging from a part (by node: from its nodes; otherwise kept where they are on it) placed again
	void PlaceChildren (vdef::VesselDef &def, const std::string &part, const vdef::VesselDef &before);

	// ---- [build] placing in the Build workbench -------------------------------

	/// A node of the ship that nothing is attached at (design frame)
	struct FreeNode {
		std::string part, node, kind;   // kind: from the kit ("stack" for a part not from it)
		Vec3 pos{}, dir{0, 0, 1};
		double size = 0;
		std::string occupant;           // [flights] (shared: the one part on it; "" none)
		bool occupantHollow = false;    // [flights] (that part is hollow: an interstage adapter)
	};
	/// shared [flights]: also the nodes one part holds, where a hollow part and the part inside it may
	/// share (NodeAccepts says which may go there)
	std::vector<FreeNode> FreeNodes (const vdef::VesselDef &def, const Catalogue &cat, bool shared = false);
	/// [flights] Whether a part (hollow: its type is marked "hollow", an interstage adapter) may go on a
	/// free node: one nothing holds, or one a part of the other kind holds (a hollow part and the part
	/// inside it share a node)
	bool NodeAccepts (const FreeNode &f, bool hollow);
	bool IsHollow (const Type &t);
	/// The nodes of a kind a part's own nodes could meet ("stack" with "stack" ...)
	bool NodesFit (const std::string &kindA, const std::string &kindB);
	/// Where a new part goes by itself: the root of an empty ship, else the free node of a kind it
	/// fits that points most nearly down (then the nearest in size). False: none (a part that
	/// mounts on a surface, or no free node)
	bool Suggest (const vdef::VesselDef &def, const Catalogue &cat, const NewPart &np, Attach &at);
	/// [impl18] The same, preferring a free node of a part (the one selected, or placed last) when that
	/// part is on the ship's axis (a stack part): a decoupler clicked after a tank goes under that tank
	bool Suggest (const vdef::VesselDef &def, const Catalogue &cat, const NewPart &np, Attach &at, const std::string &prefer);
	/// [impl18] "Only this part": a part in the middle of a stack removed alone - the part hanging under it
	/// (by a node; the one with most below it) joined to the node it hung from, where their nodes fit (kind
	/// and ring size), and moved up with all below it; what else hangs from the part (on its surface, on its
	/// other nodes) goes with it. Returns the ids removed (empty and err: not done - nothing under it, or
	/// the nodes do not fit)
	std::vector<std::string> RemoveOnly (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, std::string *err = nullptr);
	/// Make a part in symmetry: n radial copies about the parent's axis (a part on a surface; n 1..8)
	/// or with its mirror twin (mirror: a mirrorOf part); one symmetry tag for all. [impl16] On a node
	/// of a part of a symmetric set (x4 side decouplers): also on that node of each of the others
	/// where it is free. Returns their ids
	std::vector<std::string> AddParts (vdef::VesselDef &def, const Catalogue &cat, const NewPart &np, const Attach &at,
		int n, bool mirror, std::string *err = nullptr);
	/// [r19] Why a xN placement on a part's nodes cannot be made (design 19, 6.4): copies need copies
	/// free nodes of a kind the part fits on the host and the parts of its symmetric set; "" when they
	/// are there (or copies <= 1), else e.g. "x4 needs 4 free side nodes on decoupler and its 1 twin;
	/// it has 2 (decoupler3: side taken)"
	std::string RadialShortfall (const vdef::VesselDef &def, const Catalogue &cat, const NewPart &np, int copies, const std::string &host);
	/// The parts an edit of this one applies to: those with its symmetry tag and their mirror twins
	/// (itself alone if it has none)
	std::vector<std::string> SymGroup (const vdef::VesselDef &def, const std::string &part);
	/// [r19] Make a part independent of its symmetry (design 19, 6.4): its sym tag dropped (the others keep
	/// theirs; copies linked only by where they hang are tagged together), a mirror twin made a plain copy at
	/// the same place (its source's data, its placement), and a source's mirror twins likewise; a shape twin is its
	/// source's true mirror image (a panel of the other hand; [r19] a loft with a whole outline made anew mirrored, a
	/// loft's surface nodes mirrored). False: no part
	bool MakeIndependent (vdef::VesselDef &def, const std::string &part);
	/// [r19] An edit applied to a part and every copy of its symmetry (each its own call of f; a mirror twin
	/// follows its source, not called), one edit: f's first failure puts def back and returns false
	bool ForSymmetry (vdef::VesselDef &def, const std::string &part, const std::function<bool (const std::string &, std::string &)> &f, std::string *err = nullptr);
	/// [r19] The part's set is one by where its copies hang alone (untagged; identical type, size and look):
	/// edits reach all of them, a removal takes only the part unless all are asked for
	bool InferredSym (const vdef::VesselDef &def, const std::string &part);
	/// [r19] A part type that defaults to Mirror when placed off the centre plane (|x| > 0.05 m) with Single
	/// in hand: the wing and tail shapes (panel), and [r19] (task 5.1) the loft types whose templates are all tagged
	/// "surface" (the Airframe group's canopies and nacelles)
	bool MirrorType (const Type &t);
	bool MirrorsByDefault (const Type &t, double x);
	/// The part whose hulls are nearest a design-frame point ("" none)
	std::string PartAt (const vdef::VesselDef &def, const Vec3 &p);
	/// [accfixD] A part placed on a surface takes the way it is made to stand there (design 19 acceptance, M4): wheel gear
	/// (its type makes a wheel) on a surface facing the ground side (down in the ship, more than 15 deg) hangs plumb, its
	/// wheels rolling along the ship; a part with a side node (a side decoupler) stands square to its host's axis, so it and
	/// the stage on it stay parallel to the host. Anything else (a fin: up or out along the surface's normal) as the surface
	/// is. at.normal (the host's frame) changed; false: as it was (not a surface place, or nothing to change)
	bool Natural (const vdef::VesselDef &def, const Catalogue &cat, const NewPart &np, Attach &at);

	// ---- edited fields -----------------------------------------------------

	/// The fields of a kit part (kit.edited: "mass", "cg" ...) or kit element ("edited") tagged as edited.
	/// path: "parts/<id>" or "<list>/<id>" (tanks, thrusters, lights, docks, animations, actions,
	/// "gear/sets/<id>", "cockpit/camera")
	std::vector<std::string> Edited (const vdef::VesselDef &def, const std::string &path);
	/// Tag (or untag) every field of the kit's parts and elements that differs from (or again
	/// equals) what the kit gives. Parts made with another version of their type are left as
	/// they are (see NewerKit). Returns how many tags changed.
	int TrackEdits (vdef::VesselDef &def, const Catalogue &cat);
	/// [merge] The same after an edit (before: the ship as last committed): when the parts' own fields changed,
	/// their tags are put in and the ship rewired before the elements are compared (a Real ship's gear springs
	/// follow the new mass instead of reading as the author's; a typed calculated mass is pinned, not lost)
	int TrackEdits (vdef::VesselDef &def, const Catalogue &cat, const vdef::VesselDef *before);
	/// [accfixA] A ship opened that stands the other way from the stance rule (tech::StackLaunch): a stack a player built on
	/// decouplers, saved on its belly before the rule took it. Its base set (the kit's, not tagged as the author's) made
	/// again by the rule: on its tail, first. True: changed (the hangar commits it, an unsaved change)
	bool Restance (vdef::VesselDef &def, const Catalogue &cat);
	/// [accfixA] After the hangar wrote the steps from the decouplers (stages::UpdateDecouplerSequence; before: the ship just
	/// before): when they made it a stack launch, or no longer one, its stance turns with them - the base set made again by
	/// the rule (the one made before the steps, on its belly, read as the author's edit after them). True: turned
	bool StanceAfterSteps (vdef::VesselDef &def, const Catalogue &cat, const vdef::VesselDef &before);
	/// "Back to the kit's values": a field (or every field: "") of a part or element
	bool BackToKit (vdef::VesselDef &def, const Catalogue &cat, const std::string &path, const std::string &field = "");

	// ---- saving, and a newer kit -------------------------------------------

	/// Before Save: a kit part's values the definition leaves out are copied from the kit (a part
	/// may name only kit.type and kit.size; [m2a] a shape only its kit.shape and params: its
	/// generator's values), the edits tagged, the elements made. Returns how many parts were
	/// filled in; notes: what could not be (a type or size not installed, a shape's bad parameters)
	int CopyKitValues (vdef::VesselDef &def, const Catalogue &cat, std::vector<std::string> *notes = nullptr);

	/// A part made with an older version of its type than the one installed
	struct Newer {
		std::string part, type;
		int has = 0, installed = 0;
		std::vector<std::string> fields;  // the values the newer kit changes (edited ones not counted)
	};
	std::vector<Newer> NewerKit (const vdef::VesselDef &def, const Catalogue &cat);
	/// [r19] What a propellant store holds (its tank part's propellant; "attitude" the RCS store; "" not the kit's)
	std::string TankKind (const vdef::VesselDef &def, const Catalogue &cat, const vdef::Tank &t);
	/// "Take the newer kit's values": every such part (edited fields kept), the elements rebuilt.
	/// Returns how many parts changed.
	int TakeNewer (vdef::VesselDef &def, const Catalogue &cat);

	// ---- [shapes] generated hull shapes (design 5, 3; M4a; KitShapes.cpp) -------------
	//
	// The five shape primitives (Src/Orbiter/ShapeGen.h) are offered as the part types of a kit
	// "Shapes" (category "Shapes"; Type::Key "Shapes/loft" ...), their starters as its sizes, so
	// the bin, the part in hand, node snap, surface attach and symmetry work for them as for any
	// part. A shape part's editor key is kit: {shape, params, sym (, petal)} (not type and size):
	// its mesh is gen/<kind>-<hash>, baked into the ship's folder (BakeShapes) before the hangar
	// spawns it and on Save; its mass, cg, inertia, hulls and nodes come from the generator. A
	// fairing is made as its petals: one part per petal sharing the mesh (petal k turned k * 360 / n
	// about its axis), the first on the node, the others beside it on the same parent, one symmetry
	// tag. The kit model's kit-part rules (elements, sizes, looks, newer kit) leave shapes alone.

	constexpr const char *SHAPES_KIT = "Shapes";
	/// The five primitives as part types of the kit "Shapes" (the hangar's catalogue holds them)
	void AddShapeTypes (Catalogue &cat);
	bool IsShapeType (const Type &t);
	/// [r19] The primitive a shape type makes ("loft" ...): the type's id for the five "Shapes" types, the
	/// type's "shape" for an "Airframe" type (design 19, task 5.1: "fuselage" makes lofts); "" not a shape type
	std::string ShapeKind (const Type &t);
	/// [r19] The shape type a part made from a starter offers to start again from: the Airframe type whose sizes hold
	/// the starter (a template: its part's other templates), else the primitive's "Shapes" type (null: not installed)
	const Type *StarterType (const Catalogue &cat, const std::string &kind, const std::string &starter);
	/// [accfixD] The starter a shape part began as (its kit key's "starter"; once its shape is edited, "began": the one it was
	/// before): what StarterType offers to start again from (M6: an edited tank's set stays the tank's). "" none
	std::string BeganAs (const json &kitKey);
	/// [accfixD] A side node for a body hung on a side node (a side decoupler's) that has none of its own (a body of revolution or a
	/// loft, [fix 1] or a kit part made as a body along its axis: a stock tank): on its skin
	/// at the middle of its length, under it (-y), along its axis (M4: the stage stays parallel to the decoupler's host). Its
	/// kit key's "side" makes ShapeEntryOf (and, for a kit part, the kit model's entry of it) give it again. Null: no hulls
	json SideNode (const json &entry);
	/// [accfixD] fix 1 Whether an entry has a side node (a node of kind "side", or one named "side"): one test for AddPart and
	/// ShapeEntryOf, so a made node is never added twice nor under an id taken
	bool HasSideNode (const json &entry);
	/// [accfixD] A shape's parameters as typed in the Shape panel against its old ones (M6): a body of revolution drawn as a
	/// profile ("curve": its points carry its size) whose typed length or base diameter differs from its points' has its
	/// points scaled to it (its length along the axis, its radii); lengthRatio: the body's new length over its old one (1:
	/// not a body of revolution, or unchanged). Other shapes and other edits: params as given
	json TypedSize (const std::string &kind, const json &oldParams, const json &params, double *lengthRatio = nullptr);
	/// A part made by a shape generator (its kit key names a shape)
	bool IsShapePart (const vdef::VesselDef &def, const std::string &part);
	/// [4.4] A fairing petal's first petal (the part shaped; the part itself for a first): "" not a petal
	std::string FirstPetal (const vdef::VesselDef &def, const std::string &part);
	/// A shape's part entry, as a part file's size (mesh, mass, massRule, cg, inertia, hulls, nodes
	/// with their kinds, volume, area, tris; params and shape): null and err if the parameters are bad
	json ShapeEntry (const std::string &kind, const json &params, std::string *err = nullptr);
	/// Make a shape part with its own parameters (a fairing: all its petals). Returns the (first) id
	std::string AddShape (vdef::VesselDef &def, const Catalogue &cat, const std::string &kind, const json &params,
		const Attach &at, const std::string &id = "", std::string *err = nullptr);
	/// A shape part's parameters changed (M4b's editing): its mesh, mass, cg, inertia, hulls and nodes
	/// made again (fields in kit.edited kept), seated again, what hangs from it moved with it; a
	/// fairing's petals made again
	bool SetShape (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const json &params, std::string *err = nullptr);
	/// Every shape part's mesh written into <dir>/gen/ unless there already (dir: the ship's folder,
	/// Vessels/<Class>). Returns how many were written; notes: what could not be
	int BakeShapes (const vdef::VesselDef &def, const std::string &dir, std::vector<std::string> *notes = nullptr);
	/// The meshes in <dir>/gen/ that no shape part names, removed. Returns how many
	int PruneShapes (const vdef::VesselDef &def, const std::string &dir);

	// ---- [shape-edit] shape editing (design 5, 3.3; M4b): what a shape carries beside its parameters
	//   kit.nodes:  [{id, pos, normal}] mount nodes placed on its surface ("Place a node"); [accfixB] with
	//               kind "engine" and size: a stack node for an engine
	//   kit.inside: {tank: {from, to, propellant, fill}} a propellant store in its hull between two
	//               stations (its volume there x fill x the propellant's density, pooled with the
	//               ship's store of that kind)

	/// A shape part's entry from its kit key (params, and its nodes on the surface); null and err if bad
	json ShapeEntryOf (const json &kitKey, std::string *err = nullptr);
	/// The volume of a shape's hull between two stations [m^3] (0: not a loft or body of revolution)
	double ShapeVolumeBetween (const std::string &kind, const json &params, double z0, double z1);
	/// A mount node on a shape's surface (pos, normal in its frame); returns its id ("" and err: not made)
	std::string AddShapeNode (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const Vec3 &pos, const Vec3 &normal, std::string *err = nullptr);
	/// [accfixB] (B2) A node of a kind on a shape's surface: "mount" (as above) or "engine" - a stack node of ring size
	/// (0: 2.0 m) an engine hangs from by its top (kit.nodes: kind "engine", size; ids engine, engine2 ...). A template may
	/// bring such nodes (the Shuttle orbiter's three on its aft bulkhead): its entry's "kitNodes", kept in the kit key
	std::string AddShapeNode (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const Vec3 &pos, const Vec3 &normal,
		const std::string &kind, double size, std::string *err = nullptr);
	/// A node placed on a shape's surface removed (with what hangs from it)
	bool RemoveShapeNode (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const std::string &node, std::string *err = nullptr);
	/// A shape's inside tank set (tank: {from, to, propellant, fill}) or removed (null)
	bool SetShapeTank (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const json &tank, std::string *err = nullptr);
	/// A part attached on a surface moved to another point of it (its parent's frame; the surface's
	/// normal kept), seated again, what hangs from it with it; [r19] (task 5.2) rebury: its root (and those of the
	/// panels on it) buried again there (false: left for the end of a drag)
	bool MoveOnSurface (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const Vec3 &pos, std::string *err = nullptr, bool rebury = true);
	/// [gizmo19] A rigid move of a placed part and the parts of its symmetry (KitMove.cpp): a point x of it goes
	/// to R (x - c) + c + t (design frame; R row-major, a rotation); each part of its symmetry takes its own
	/// image of the move (a mirror twin moves its source, mirrored; radial copies turned about their host's
	/// axis), what hangs from them moves with them, a part on a surface keeps its place there. False: not done
	bool MovePart (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const vdef::Mat3 &R, const Vec3 &c, const Vec3 &t, std::string *err = nullptr, bool rebury = true);
	/// [gizmo19] A part on a surface slid so its mount point is at mount (design frame), the parts of its
	/// symmetry to their images of it (MoveOnSurface each; rebury as there). False: not done (def as it was)
	bool SlideOnSurface (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, const Vec3 &mount, std::string *err = nullptr, bool rebury = true);
	/// [accfixB] (B2) Checks' "Point the main engines through the centre of gravity" (KitMove.cpp): the liquid engines that
	/// lift the ship off (tech::AimableEngines) canted together - one turn about each engine's mount, across the thrust -
	/// aiming the lift-off thrust line (tech::LiftThrustMiss) within 5 mm of the CG; done when it ends within 5 cm and no
	/// engine's thrust turned more than 25 deg in all. Only a one-ship stack (tech::ThrustLineChecked): a stack of docked
	/// members is never changed. said: what was done (the most any engine turned), or why not. False: nothing done (def as it was)
	bool AimEngines (vdef::VesselDef &def, const Catalogue &cat, std::string *said = nullptr, const vdef::AutoInertia &autoInertia = nullptr);
	/// The propellant an inside tank holds [kg] (0: none)
	double ShapeTankMass (const vdef::VesselDef &def, const Catalogue &cat, const std::string &part);

	// ---- [r19] surface attach for shaped parts (design 19, 6.3 and 11; task 5.2) ----------------

	/// A part placed off the nodes on a hull's surface: a type that mounts on a surface ("attach": the panels and
	/// plates), or a size tagged "surface" (the Airframe group's wings, tails, canards, flaps, nacelles, canopies)
	bool SurfaceMounted (const Type &t, const json &entry);
	/// The span-wise distance [m] a wing's root is extended inward (from its mount, along -x of its frame) until
	/// the root chord's points are inside its host's convex hulls (bisection, 1 mm; points that no extension up to
	/// the inset's 2 m puts inside, off the host's ends, are left out); applied as the panel's "inset". -1: not a
	/// panel on a surface, or no host hulls
	double RootExtension (const vdef::VesselDef &def, const std::string &wingPart);
	/// A shape's cabin view (its kit key): the cockpit camera's place in the part's frame, at the cabin's forward
	/// third (the middle of it) on the centre line (x = 0), at 60 % of the skin's height there; it looks along +z.
	/// False: no cabin
	bool CabinView (const json &kitKey, Vec3 &pos);
	/// [r19] (task 5.3) The same, and the skin's bottom there (y, the part's frame)
	bool CabinView (const json &kitKey, Vec3 &pos, double *bottom);
	/// [r19] (task 5.3) The pilot's eye of a part's cabin in the ship (the part's frame): CabinView's, raised under a canopy
	/// on it (a surface loft hanging from the part, upright, over the camera's station) to CANOPY_EYE of the way from the
	/// skin's bottom to the canopy's top there. False: no cabin
	/// [r19] (task 5.3 fix 1) When the camera's station falls under the canopy's sloping front (the canopy's top there more
	/// than CANOPY_SLOPE below its crown, its highest point on that line), the eye goes under the crown instead, CANOPY_HEAD
	/// below it (a seated pilot's eye to the glazing over the head)
	constexpr double CANOPY_EYE = 0.75, CANOPY_SLOPE = 0.3, CANOPY_HEAD = 0.7;
	bool CockpitEye (const vdef::VesselDef &def, const std::string &part, Vec3 &pos);
	/// [r19] (task 5.3) A shape's cabin region: its volume [m^3] and its centre (the part's frame: the volume's centre along
	/// the axis, on the centre line half way up the skin there), where its fittings' mass goes. False: no cabin
	bool CabinCentroid (const json &kitKey, Vec3 &centre, double &volume);
	/// [fix2] The panel's inset typed by hand (Shape mode's "Sunk into the hull" field): its root no longer buried by
	/// the kit (true), or the kit's again (false: Start again from). Set by the caller that knows; SetShape never infers
	/// it. False: no such part
	bool SetInsetByHand (vdef::VesselDef &def, const std::string &part, bool byHand);
	/// [fix2] The part's root (a surface panel's), and those of the panels on it or on its mirror twins, buried again
	/// (AddPart, MoveOnSurface, SetShape, a size change and MovePart do it; the gizmo once a drag ends)
	void ReburyRoots (vdef::VesselDef &def, const Catalogue &cat, const std::string &part);

	// ---- [impl16] engines with nothing they can burn ---------------------------

	/// A kit engine's thruster that has no propellant it can burn: no tank (no store of its kind in
	/// its island), or a tank of another kind (picked by hand)
	struct Unfed {
		std::string thruster, part;      // the thruster, the engine part that made it
		std::string needs;               // its propellant ("fusion", "hydrogen" ...)
		std::string tank, tankHolds;     // the tank it draws from ("" none), what that tank holds
		std::vector<std::string> has;    // the propellants the ship's tanks hold (attitude and solid left out)
	};
	std::vector<Unfed> UnfedEngines (const vdef::VesselDef &def, const Catalogue &cat);
	/// "Fill the tanks for the engines": the tanks in each unfed engine's island that can hold its
	/// propellant are set to it, the elements rebuilt. Returns how many tanks changed
	int FeedEngines (vdef::VesselDef &def, const Catalogue &cat);

	/// [thruster] The inspector's thrust field for a thrust [N]: N under 1 kN (a Hall thruster's 1 N), else kN.
	/// The field shows thrust / per with fmt and drags by step (in the field's unit).
	struct ThrustField { double per; const char *fmt; double step; };
	ThrustField ThrustFieldFor (double thrust);
	/// [r19] The same, then for an engine still with nothing it can burn on its own stage: a tank of its
	/// propellant in a docked member (members: the stack's member definitions by member id; one joined to the
	/// ship, the first that has one) - a crossfeed: its "tank" the member's ("<member>/<tank>"), then the ship's
	/// own of its kind ("feed"), kept as the author's (edited). Returns how many tanks and engines changed
	int FeedEngines (vdef::VesselDef &def, const Catalogue &cat, const std::map<std::string, const vdef::VesselDef*> &members);
	/// Another part as the ship's first (root) part: each link from it to the old root turned round
	/// (the same nodes; a part on a surface: its host hangs from it by no node), the parts listed
	/// from the new root out, the elements rebuilt. False and err: not done
	bool Reroot (vdef::VesselDef &def, const Catalogue &cat, const std::string &part, std::string *err = nullptr);

	// ---- rules (Doc/PartKit.md, "Parts in a ship") ---------------------------

	constexpr double G0 = 9.80665;          // [m/s^2] (Isp in seconds to m/s)
	constexpr double RCS_THRUST = 400.0;    // [N] an attitude jet whose part file gives no thrust
	constexpr double RCS_ISP = 220.0;       // [s] the attitude propellant's
	constexpr double RCS_PER_JET = 10.0;    // [kg] attitude propellant a part with jets carries per jet
	constexpr double EXHAUST_LENGTH = 9.0;  // an exhaust flame's length, in nozzle-exit diameters
	constexpr double SOLID_GIMBAL_RATE = 10.0; // [r19] (task 6.3 fix 1) a shaped solid motor's nozzle: its gimbal's rate [deg/s]
	constexpr double BASE_STIFFNESS = 5e6, BASE_DAMPING = 5e5; // the fallback touchdown points'

} // namespace kit
} // namespace creator

#endif // !__CREATOR_KIT_H
