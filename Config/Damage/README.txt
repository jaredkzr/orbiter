Vessel damage: structure of vessel classes
==========================================

With the damage model on (Launchpad: Options > Damage, or DamageModel = 1
in Orbiter.cfg; ORBITER_DAMAGE=1 in the environment turns it on without
changing the configuration, for tests), vessels can break up: when a
joint of their structure is overloaded, the parts beyond it break off.

A vessel's structure is made automatically from its external meshes: their
surface is divided into parts of similar size which hang together
(vessels symmetric about their x = 0 plane get symmetric parts). The parts
form a tree: the core part, at the vessel's origin (its centre of
gravity), and the others hanging from it by joints, one part from
another. The empty mass is shared out by surface area.

A joint's strength is the largest force it carries in the design load
cases, times the safety factor (each joint varies by up to 10%, so that
symmetric parts do not fail together):

  - the parts beyond it accelerated at the design load factor,
  - aerodynamic forces at the design load factor along each axis (shared
    by the parts' projected areas: wings carry their lift), and the same
    in balance, without a moment about the centre of gravity,
  - each group of engines (main, retro, hover) at full thrust,
  - landing at 3 g on the gear (the first three touchdown points; a
    station, which never lands, leaves this out: LANDINGLOAD 0).

In flight (damage model on), each step the forces on each part (thrust on
the engines' parts, aerodynamic forces by projected area, control
surfaces, ground and vessel contacts where they touch) and the vessel's
motion (acceleration, turning) give the load of every joint. The moment
of the air's forces is shared with them: more pressure on one side or end
than on the other, so a wing that rolls the ship carries that itself (a
small part takes no more of it than turns its own mass). A payload's
latches hold the default design load, or six tenths of the carrier's own
if that is more, times the safety factor. Impacts are
taken to decelerate the structure over a crush stroke of 0.3 m.

A joint loaded beyond its strength breaks - the core part's joints as
any other: the part and those beyond it fly off as a piece of debris,
and the core and whatever still holds to it stay the vessel. Several
joints can break in one step:

  - joints whose own parts are struck (the forces on the parts beyond
    them alone are more than they can pass on) break together;
  - otherwise the most overloaded joint breaks first;
  - a joint passes on at most its strength: what is left of the vessel
    then moves by the forces that still reach it (those on its own
    parts, and the strength of each joint that broke), and the joints
    left are loaded by that motion. A blow that tears a gear leg off
    does not load the wings by decelerating the whole vessel, as if the
    leg had held.

A part torn off keeps the impulse its joint could not pass on (it is
stopped at most by what it struck); the vessel loses as much (momentum
is conserved).

The vessel breaks up as a whole only when its core part fails: when the
forces put into the core - those on the core part itself (contacts where
it touches, thrust, air), each of its joints' (at most their strength),
the blow the pieces broken off could not carry away (a nose crushed
against another ship at speed: the rest of the ship is stopped all the
same), and its own inertia (its structure and the propellant and
payloads it holds) - exceed 3 times what it is built to carry: its mass
at the design load factor times the safety factor, and the strengths of
the joints it still holds. (A core with no joints left breaks up when
its acceleration passes 3 times the default design load; a core spun so
fast that its halves, half its radius out, are pulled apart beyond that
- or torn so by a black hole's tides - breaks up too.) For the
Delta-glider landing on its gear: up to 15 m/s of sink nothing breaks;
at 16-25 m/s the sections the gear and the belly hang from break off
and the rest stays whole; from 30 m/s it breaks up. Diving into the
ground at 160 m/s, or meeting another ship head-on at 120 m/s, it breaks
up.

Each part also has a skin temperature: heated by the air's stagnation
heat flux over its area facing the flow, cooled by radiation. A part
hotter than MAXTEMP burns off (the core part: the vessel breaks up).

Below a gas giant's crush pressure (GGCrushPressure in the planet's
configuration, 23 bar) vessels are crushed.

A file named after the vessel class overrides the defaults:

    Config/Damage/<classname>.cfg

    LOADFACTOR 12        ; design load factor [g] (default 6)
    SAFETY 1.5           ; safety factor (default 1.5)
    LANDINGLOAD 3        ; [g] design landing on the gear (default 3; 0: none)
    STRENGTH 3.5e5       ; [N] least strength of a joint (default: from the load cases alone)
    PARTS 16             ; number of automatic parts (default: from the size)
    INDESTRUCTIBLE       ; the class never breaks up
    MAXTEMP 1800         ; [K] skin temperature at which a part fails (default 1800)
    CRUSHPRESSURE 5e6    ; [Pa] pressure it withstands (default: the planet's)

Parts can be given explicitly (before the automatic ones are made from the
rest), by a box in the vessel frame [m] or by mesh groups (mesh:group,
indices from 0), optionally with their own load factor or a joint strength
[N]. A part's name is one word; an underscore in it stands for a space:

    PART left_wing BOX -9 -1 -8  -3 1 0  LOADFACTOR 9
    PART Gear GROUPS 0:12 0:13 STRENGTH 2e5

and a mass of its own [kg] (the rest of the empty mass is shared out by
area among the other parts as before), for parts much lighter or heavier
than their area suggests, such as large solar arrays:

    PART left_array BOX -60 -4 4  -26 1 40  MASS 1100 STRENGTH 5e4 LEAF

LEAF: nothing hangs from the part (the parts form a tree outward from the
core, each hanging from the one it touches nearest the core; a module
beyond an array wing should hang from the module next to it, not from the
wing).

The parts of a vessel can be listed with VESSEL::GetPartCount and
GetPartInfo (in Lua vessel:get_partcount, get_partinfo: also the load of
each joint and each part's temperature). VESSEL::BreakPart breaks a part
off (vessel:break_part); the module is told of parts lost by
VMSG_PARTLOST (clbkGeneric).

The skin
--------

Points of the skin can be followed one by one, by the way they face the
flow and how sharp the hull is there:

    HEATPOINT nose_cap POS 0 0 5  NORMAL 0 0 1  RADIUS 0.4 MAXTEMP 2900 SKIN 1.2e4 ON nose
    HEATPOINT bulkhead POS 0 0 4  NORMAL 0 0 1  RADIUS 0.8 MAXTEMP 1150 SKIN 1.6e4 ON body BEHIND nose

RADIUS: of curvature [m] (default 1); MAXTEMP: it burns through [K]
(default 1800); SKIN: its heat capacity [J/(m2 K)] (default 7500); ON:
the parts it is on, which are lost as it burns through (none: only what
is behind it is uncovered) and which fail by their points alone, not by
the class's MAXTEMP; BEHIND: the parts or points that cover it (they are
given before it): the flow does not reach it until one of them is lost or
burnt through, or the vessel's module opens it (VESSEL::OpenHeatPoint).
So a hull that has lost a piece of its heat shield burns through from
there inwards; when a point on the core part does, the vessel is
destroyed. VESSEL::GetHeatPoint (Lua: vessel:get_heatpoints) reads them;
a scenario keeps their temperatures (SKINTEMP).

Scenarios
---------

A vessel's lost parts are saved with it (the number of parts first, then
the indices of those lost; they are read only if the vessel still has
that many parts):

    DAMAGE 10 8 9

Debris is saved after the ships, each piece with its state (at rest: its
position and orientation in the planet's frame; in motion: relative to
its reference body) and the triangles of the vessel's meshes it was made
of (by mesh file name, group, offset and triangle indices), and its hulls:

    BEGIN_DEBRIS
    PIECE GL-01 aft left section 2
      SOURCE GL-01
      MASS 847.66
      REST Earth 905513.44 3049633.31 -5519923.72
      LROT ...
      GROUP DG\deltaglider 28 -8.2 0.1 1.6 12-40 52 ...
      HULL 24 ...
    END
    END_DEBRIS

Pieces of meshes made by a vessel module (without a file name) are not
saved. A vessel that broke up is saved only if it is the focus vessel (as
the ghost following its wreck, DESTROYED).
