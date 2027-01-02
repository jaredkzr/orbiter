# DeltaGlider V

A near-future, nuclear Delta-glider and the first ship flown by the ship
systems engine (`Doc/Systems.md`). Two bimodal nuclear reactors heat the
hydrogen of its main, hover and retro engines and make its electric power;
its RCS is chemical, on its own tank. Design:
`docs/superpowers/specs/2026-12-14-deltaglider-v-design.md`.

**Status (M3):** it flies on its own hull (concept 5 with the two-panel V
radiator and the bay, in the Chaser livery), modelled in Blender
(`Utils/VesselKit/DeltaGliderV/blender`), with the stock Delta-glider's
realistic mass, thrust and Isp (the "option 1" choice: Delta-glider-class, not
real nuclear-thermal numbers) and aerodynamics measured from the hull (see
"Aerodynamics"). Its panel comes in M4. The stock DeltaGlider module is not touched.

The hull reaches the module as `Meshes/DeltaGliderV/dgvb.msh` (stored with
every animation at 0: gear up, everything shut) and `DgvHull.h`, written by
`Utils/VesselKit/DeltaGliderV/blender/dgv_hull_h.py` from the hull's export
(`hinges.json`) and the mesh: every hinge, the nozzles and RCS jets, the docking
port, the pilot's eye, the touchdown points (wheels or belly, then the hull's
outermost points), the cross-sections and inertia measured from the mesh (the
hull as a uniform solid), the navigation lights, the aerodynamic numbers and
where the masses are. ctest `VesselKit.DGVHull`
checks the header is current.

Module `Src/Vessel/DeltaGliderV`; class `DeltaGliderV`
(`Config/Vessels/DeltaGliderV.cfg`); systems `Config/DeltaGliderV/systems.json`
(`SystemsFile` in the class file). Scenarios: `Scenarios/DeltaGlider V`.

## Aerodynamics

The forces come from the hull's shape. `dgv_aero.py` measures the mesh and
`DgvHull.h` holds the result (`AERO_*`, `FIN_*`, `BODY_*`, `MASS_*`):

- subsonic: a vortex lattice on the plan form (154 m², span 18.2 m): lift slope
  2.4 to 2.9 per radian, its centre, and the elevons' lift;
- hypersonic: Newtonian impact on the faces the flow sees, over all angles of
  attack and sideslip;
- the fins, the body from the side, the plan form's centroid.

`AeroModel` (`DeltaGliderV.cpp`) puts these forces where they act and takes the
moments about the centre of mass; between Mach 0.9 and 6 it blends them with
linear supersonic theory. Skin friction, the transonic drag peak, vortex lift and
the stall (28 to 42 degrees) are estimates, not measurements.

**Centre of mass.** The hull's part masses and tanks put it 1.0 m (full) to 1.2 m
(empty) behind the model's origin. This moves only the point the aerodynamic
moments are taken about: engines, RCS, docking and ground contact still use the
origin, as Orbiter does. Below Mach 1 the airframe alone is therefore unstable in
pitch; on an entry it balances at a high angle of attack.

**Flight computer** (`FlightControl`). The stick asks for an angle of attack and
the computer moves the elevons and rudders to hold it:

| Control | Effect |
|---|---|
| Hands off | the angle whose lift carries the weight, so the path stays straight; at most 5° (12° below Mach 0.6) |
| Elevator trim | up to 40° more, or 10° less |
| Airbrake | its rams hold 150 kN: all of it out up to 25 kPa, less above (advisory AIRBRAKE HELD BY AIR LOAD) |
| Stick | up to 25° either way (slow: to 25° in all), within +9 g and −3 g |
| Roll stick | the elevons apart by up to ±10° (±18° in slow flight), with a rate damper; in slow flight it asks for a roll rate, up to 60°/s, 40°/s with the gear down |
| Pedals | up to 10° of sideslip, less at high dynamic pressure |

It never asks for an angle the elevons cannot balance. For an entry use full
trim: it holds 33° with full tanks, 38° at 30 % and 42° nearly empty. Above
Mach 3 the RCS adds what the surfaces lack (under 1 kg in four minutes of steady
entry).

**Fast flight.** Above Mach 6 the airframe turns its nose away from the flow, and
past a few degrees of sideslip nothing brings it back in thick air. So above
Mach 4 the flight computer keeps it there:

- the roll stick asks for 20°/s at most, less with the nose high (7°/s at 30°),
  and the nose turns with the roll, about the flight path;
- the pedals ask for up to 1.5° of sideslip, and for none above 25° of angle of
  attack, where the wing shades the rudders;
- it goes no lower than the angle from which the elevons can raise the nose again
  (about 7° nearly empty);
- it holds the ship from the first air on (20 Pa, about 100 km up in an entry),
  and from 80 Pa the stick's own share of the RCS is left out: the computer uses
  the jets, and the two do not work against each other;
- above 400 Pa it switches an attitude autopilot (Prograde and so on) off, which
  could only burn propellant against the flow;
- hands off the jets rest. They fire for the stick, and longest to bring the nose
  down again after a hard pull: between about 10° and 20° the elevons alone cannot.

With the RCS switched off the surfaces fly the ship alone, and the stick stays
within what they can hold: it pulls no further than the elevons can bring the nose
back from (a degree or two above the trim), and rolls gently with the nose high.
For more, trim or switch the RCS on. The jets still fire if the ship is turning
away from the flow all the same (more than 4° of sideslip, or 20° off its angle),
until it is straight again.

It comes round by itself from flying backwards or sideways at 80 km. Spinning at
50 km it does not. `Scenario.DGVEntryTest` flies this from Mach 30
to 3.5, and measures what the jets use.

**Take-off and landing.** The control surfaces answer the stick from the start
(a scenario's `AFCMODE 0` or the surfaces' switch turns them off). On the wheels
and in thick air below Mach 2.5 the stick leaves the RCS alone, unless the hover
engines run; the autopilots still use it.

- On the wheels the stick asks for a rate of the nose, 5°/s at most and up to 12°
  (the tail touches at 17°). The weight lies ahead of the main wheels: with full
  tanks the elevons lift the nose from about 93 m/s, and the ship leaves the
  ground at about 107 m/s. Pull early and hold: it rotates when it can.
- With the gear down the stick has 8° instead of 15°, up to 16° in all, rising at
  5°/s and between 0.3 and 1.6 g, and half the roll. Let go, it holds its climb.
- The rudder keys (Q, E) turn the nose wheel and the rudders together, the wheel
  up to 20°, at speed as far as it turns the ship with 0.25 g. A and D do not steer.

In slow flight what the surfaces cannot give comes from the main engines (Thrust
vectoring, below), then from the RCS: at 50 m/s in a glide with the gear down full
stick rolls at about 40°/s and pulls at about 10°/s. The stick asks for 25° of
angle of attack at most there, the elevons serve the pitch before the roll, and
the roll follows the flight path, slower the higher the nose and the more the ship
slips: let go after any combination of full stick and pedals, it is quiet again
within a few seconds (`Scenario.DGVSlowStickTest`). Pulled up until it stands
still in the air, the jets steady it while it falls back into the wind.

`Scenario.DGVTakeoffTest` flies this with the RCS off, `Scenario.DGVHandlingTest`
the landing gear, slow flight, thrust vectoring and hard rolls.

**Landing gear.** Each leg has an oleo strut with 0.34 m of travel (the nose
220 kN/m, the main legs 450 kN/m), with torque links that fold as it goes in; at
rest it is in by 8 to 25 cm, by the load, and past its travel it bottoms out hard.
The tyres turn by the friction of the ground: they spin up at touch-down, which
holds the ship back for a moment, and run down on their bearings in the air. The
pedals' brakes stop the ship; raising the gear brakes the wheels before they enter
the wells (with the hydraulics).

The surfaces are hydraulic: without the `hydraulics` load they trail and nothing
holds the ship in the air. A broken-off elevon or fin no longer gives any force,
and the computer flies on what is left.

Time acceleration: steady up to steps of 0.2 s (10× at 50 frames a second). In
longer steps it gets loose, as the stock DG does.

ctest `Scenario.DGVAeroTest` (and `Damage.`) flies these cases from Mach 0.45 to 25.

## Engines

| | Thrust (vacuum) | Fed by |
|---|---|---|
| Main | 2 × 160 kN | reactor 1 the left, reactor 2 the right; valves `main_valves` |
| Hover | 182.5 kN (3 nozzles, balanced about the centre of mass) | both reactors, half each; valves `aux_valves`; hover doors open |
| Retro | 2 × 34 kN | both reactors, half each; valves `aux_valves`; retro covers open |
| RCS | 24 jets: nose, wing tips, tail (couples as the DG's) | its own 600 kg tank; valves `rcs_valves` |

The main engines are on gimbals: up to 15 degrees from straight aft in any
direction, at 10 degrees a second. The hydraulics move them; without, they stay
where they are. In **Auto** (the default) their thrust together goes through the
centre of mass: with equal thrust they stay parallel, with one engine out the other
points straight through it (14.9 degrees), and they allow for payloads, which raise
the centre of mass by some centimetres.

**Thrust vectoring** (in Auto; the checkbox on the gimbal panel, on by default): the
stick also steers with the main engines, while they burn. Both turn up or down to
pitch, to a side to yaw, one against the other to roll. In the air they give what the
control surfaces lack, up to 8 degrees off; on the wheels only at speed. In vacuum
the stick asks for a rate (10 degrees a second, 20 in roll) with at most 3 degrees,
and the engines stop the turn when it is let go. The autopilots do not use it.

In **Manual** they stay
as set: the nose is pushed towards where they are set. Full thrust hard over turns the
ship fast enough within about three seconds to tear the wings off; the panel shows the
turn rate from 30 degrees a second.

The gimbal panel is on the head-up display: the tag GIMBAL AUTO (or MAN) at the
upper left, from the pilot's seat. A click, or Alt+G in any view, opens
it: Auto and Manual, and a dial for each engine (left, right). The ring is the
travel, the dot where the engine points, the green circle where the thrust would
pass through the centre of mass. In Manual drag the dots, both together or each
alone; Centre sets them straight. In Auto the checkbox turns thrust vectoring on and off. Manual starts from where Auto had them. The tag
is amber without hydraulics. Controls: `gimbal_auto`, `gimbal_vector`, `gimbal_l_pitch`,
`gimbal_l_yaw`, `gimbal_r_pitch`, `gimbal_r_yaw` (degrees; + is nose up, nose
right), saved and recorded with the others; the angles they are at:
`dgv:gimbal_l_pitch` and so on.

The retro nozzles look forward and out of the nose; their thrust is taken
through the centre of mass, as the stock DG's, so a retro burn does not pitch
the ship. Yaw and sideways translation share the side jets: a pair at the
nose and a pair on the engine fairings' outboard flanks, over the wing root.
A yaw fires one of each on opposite sides; a sideways push fires both on one
side, the tail's 1.27 times harder, so it does not yaw.

Plumes: hot hydrogen, drawn as the graphics client's hydrogen-oxygen flame.
In vacuum it is far fainter and shorter (no burning, almost nothing to glow:
a short faint core in the dark, nothing in sunlight); in air the hydrogen burns
as it mixes, so with the air's pressure it brightens up to the hydrogen-oxygen
flame at sea level (invisible by day, a glow at night, a thin steam).

Damage: the hull breaks at its joints (`Config/Damage/DeltaGliderV.cfg`, written
by the Blender exporter): nose petals, gear, elevons, airbrakes, engine bells,
fins, the reactor pods, the radiator halves, the bay doors, the nose, cockpit,
wings. The systems see what is lost: a radiator half broken off halves the
radiator (`rad_lost`); a reactor's pod broken off scrams that reactor for good
(`rx1_lost` the left, `rx2_lost` the right; the other runs on).

The hover doors open by themselves when the hover engines are asked for
thrust (about 2 s; no hover thrust until they are open) and shut 5 s after.

Isp 40 km/s in vacuum (32 km/s at sea level). Main, hover and retro share the
hull's tanks: 12.9 t of metallic hydrogen. That is future technology: hydrogen
held as a metal that stays metallic without pressure, about ten times as dense as
liquid hydrogen (about 700 kg/m³; Silvera & Cole 2010), so 12.9 t takes about 18 m³
of the 41 m³ of tanks modelled in the hull (under the bay, beside it, under the
cabin floor, aft, in the pods and the wing roots). Liquid hydrogen would fill them
with only 2.8 t. That is about 30 km/s of delta-v from full tanks. The plumes are faint (hot hydrogen hardly glows).

Each step every reactor is asked for a thrust flow (its own main engine's
throttle plus half the hover and retro flow, in units of one main engine's full
flow) and gives it after a 5 s ramp, only while it is **on**. An engine's
thrust is its nominal × the share its reactor gives × its valves powered: no
thrust from a reactor that is off, starting (4 minutes) or scrammed. While a
reactor thrusts, its waste heat leaves with the hydrogen.

A full DG-V weighs 24.5 t (11 t empty, 12.9 t hydrogen, 0.6 t RCS propellant),
heavier than its hover thrust on Earth, as the stock realistic DG is: the hover
engines give 182.5 kN in vacuum but 146 kN at sea level (Isp 32 km/s there), so
hovering from a sea-level pad needs under 14.9 t: a quarter of the hydrogen
(18.6 t, about half, high up where the air is thin).

## Power and heat

- Buses `main_a` (reactor 1), `main_b` (reactor 2) and the essential bus `ess`
  (a 10 kWh battery), with ties `tie_ab`, `tie_a_ess`, `tie_b_ess`.
- Each reactor gives up to 15 kW electric (25 % efficient: three times that
  as heat), less as its core passes 620 K, and scrams at 700 K (it stays
  scrammed until switched off with the core cool). It keeps making decay heat
  after it stops.
- The **radiator** (two panels, 32 m², both faces) carries the reactors' waste
  heat. Stowed it sheds 3 %: enough for the ship's own loads, not for the bay's
  1.5 kW (the reactors run hot, RX HOT, within hours). It takes 50 s to deploy
  or stow, needs the hydraulics, and will not deploy above 5 kPa dynamic
  pressure. Its switch is `rad_switch`; `rad_deployed` is its real state.
- The cabin is insulated from the hull; its coolant loop runs through an 8 m²
  radiator behind a bypass valve that holds the cabin just above its set point
  (`cabin_temp_set`, 294 K), and a 1.5 kW heater holds it from below: 294 ±
  1 K in any attitude in orbit and on the pad.

| Load | Bus | W | What it does |
|---|---|---|---|
| `avionics` | ess | 800 | flight computers |
| `hud`, `mfd_l`, `mfd_r` | ess | 60, 40, 40 | the HUD and the two MFDs go dark without power |
| `o2_reg`, `scrubber` | ess | 20, 150 | cabin oxygen, CO2 removal (6 kg a day: enough for five) |
| `rcs_valves` | ess | 40 | the RCS |
| `main_valves` | main_a | 60 | the main engines |
| `rx_pump` | main_a | 400 | the reactors' coolant loop to the radiator |
| `bay_power` | main_a | 1500 | the payload bay |
| `aux_valves` | main_b | 60 | hover and retro |
| `hydraulics` | main_b | 300 | gear, doors (bay, hover, nose, hatch, retro covers), radiator, airbrake: they stop where they are without it |
| `cab_pump` | main_b | 150 | the cabin's coolant loop |
| `lt_strobe` | main_b | 40 | strobes |
| `x_feed` | main_a | 200 | the pump that joins the two reactors' coolant |
| `lights` | main_b | 200 | navigation lights; the lamps in the bay, gear wells and docking tunnel (on while open) |
| `lt_land` | main_b | 400 | landing lamps on the nose leg (lit only with the gear down) |
| `lt_dock` | main_b | 150 | docking floodlight |
| `lt_flood` | main_b | 120 | floodlights on the wings and fins |
| `lt_area` | main_b | 120 | area lights: eight flush lamps in the lower hull, for the ground about the parked ship |
| `lt_cabin` | main_b | 60 | cabin light |
| `cabin_heater` | main_b | 1500 | the cabin heater (thermostat) |

## Reactor controls

At rest they change nothing: the reactors run themselves. For each reactor (`rx1_`, `rx2_`):

| Control | Does |
|---|---|
| `mode` | 0 cold standby (a tenth of the electricity, no thrust), 1 automatic, 2 power (no thrust), 3 hot standby (thrust in 1 s, not 5; 30 kW more heat) |
| `scram` | the button: shuts it down at once |
| `cool` | held: emergency core cooling, 1 kg/s of the ship's hydrogen, down to 400 K |
| `manual`, `drums` | manual drum control: the power follows the drums (4 s lag); thrust at most theirs |
| `mstart` | manual start with the drums: about 75 s, not 240; opened too fast for 3 s, it scrams |
| `inhibit` | scram inhibit: no automatic scram or derating; above 750 K the core wears for good, and at no integrity it is lost |

`x_feed` joins the two reactors' coolant, so one core's heat warms or leaves through the other. `h2_dump` vents the main
tank at 20 kg/s (the auxiliary valves need power). Above 100x time acceleration manual control goes back to automatic.
The guarded controls are not on the Systems MFD's list; they are on the panel's Reactors page and in the channels
(`sys:ctrl:rx1_mode`; readings `sys:rxflux:`, `sys:rxcore:`, `sys:rxcool:`, `sys:rxlimit:<reactor>`). Test: `DGVReactorTest`.

## The cockpit (F8)

The cabin seats a pilot, in the middle under the three-pane windscreen, and four passengers in two rows behind. F8 goes from
the glass cockpit to the **pilot's seat** and back: **Main** ahead, **Docking and bay** on the left, **Reactors** on the right,
**Systems** below Main, and free look (drag with the right mouse button, or the arrow keys; looking back, the head leans round
the headrest). Alt and the arrow keys (Orbiter layout: Ctrl) turn the head: from Main left, right and down to the other consoles, and back.

Alt+Left from Docking is a **passenger's seat**: a view only, nothing is in reach (Alt+Right leads back). With the living
module aboard, Alt+Left leads on into it.

**In the cabin** (O, Leave or return to seat, SEAT once more while seated, or Alt+Up from a passenger's seat): the pilot moves about the cabin, the
airlocks and the living module. In free fall they float; with weight (on the ground, in the air, under thrust) they walk, step
over sills, stoop under door frames and climb down into the footwell. Walls, furniture and shut doors stop them.

| | |
|---|---|
| W A S D | ahead, left, back, right, the way the head is turned |
| Shift, Ctrl | floating: up, down. On foot: climb up, get down |
| Q, E | turn left, right |
| right mouse button | look round, all the way |
| F, click | use what is under the pointer, or straight ahead; words beside it say what that does |
| O | back to the pilot's seat |

Within reach (about 1.2 m) every switch of the panel works as from the seat, the right button on guards, main throttles and wheel
brakes too. Besides: both airlocks' doors and hatches, by the leaf or
the hand wheel beside it, under the same rules as their switches (none shuts on the one in it); the seats, to sit down in; the two
suit lockers in the nose. In the living module: table, each bed by itself (the table goes first), drawers, lockers, the food warmer,
the washroom's door, reading lamps, the water dispenser, the keys on its panel; without weight the drink pouches and the checklist float when let go.
While out of the seat these letters are the pilot's: they do not reach the ship.

**Small things.** On the rear wall, on the ship's right-hand side, is a rack with a pen, a torch, a multitool, a roll
of tape and a drink pouch. Out of the seat, a click takes one in hand; another lets go of it; hold the button and release to throw it
(longer: harder). A click on its place in the rack puts it back, sitting down too. In free fall what is let go drifts and
bounces off the walls; under thrust it goes aft; with weight it falls and lies still. The torch shines while it is out of the rack.
Things do not touch each other. They are saved with the flight (`LOOSE` lines), and one that gets out of the cabin is back in the rack.

The **capybara** in its space helmet hangs from the ceiling by the windscreen. It goes by the real motion of the ship at its hook, the attitude jets' small pushes too: it floats in free fall, hangs back under thrust, lags behind and leans out in a turn, and hangs straight down while the brakes hold the ship against the engines. A click gives it a nudge.

The **overhead pod** has two reading lamps and two air outlets, also within the pilot's reach from the seat. A click on a lamp
switches it, also with the ship shut down (they hang on the battery); with the button held its light follows the pointer. A click on an outlet opens or shuts it: open, it hisses while the CO2
SCRUBBER's fan runs, and helps clear a frosted windscreen (`POD` line).

**Shades and visors.** Each of the seven windows has a pleated shade, and two tinted visors hang above the panel. A click draws one
all the way, or puts it away; with the button held it follows the pointer and stays where it is let go. From the pilot's seat the
windscreen's three are in reach, from a passenger's seat and out of the seat the others. A shade keeps the sun out: the
cabin gets darker as they close. From outside they hardly show behind the dark glass.

**The pilot's seat** slides 10 cm back and 5 cm ahead, rises 4 cm and sinks 5, and leans back to 24 degrees: three rockers on the SEAT panel, on the
slanted plate to the right of Main; hold them. The eye goes with it. The round button puts it back.

**The kneeboard** hangs by the seat on the left. Look down at it (Alt+Down from Systems) and click it; that, or Alt+T, brings out an electronic page with thirteen checklists, from the start of the
reactors to a spacewalk, a fire and a leak, and opens it at the one that fits the moment. An item with a ring ticks itself when the ship is so; one with
a box is the pilot's, with a click. The next one due is marked. PREV, NEXT: other lists; RESET: this list's ticks off; STOW, or
Alt+T again: away. It is on an arm beside the seat.

They are saved with the flight (`SEAT`, `VISORS`, `SHADES`, `KNEE` lines). Channels, to read and set: `dgv:fit:seat:slide`, `:height` [m], `:recline`
[rad], `dgv:fit:visor:L`, `:R`, `dgv:fit:shade:<L0, L1, L2, M, R2, R1, R0>` (0 up .. 1 down; 0 the rearmost), `dgv:knee:open`, `:list`; to read:
`dgv:knee:items`, `:done`, `:tick:<n>`. Tests: `Input.DGVFit`, `Input.DGVFitLoad`.

**Meals.** The rack on the rear wall's other side holds three meals and the camera. A click takes a packet in hand; a click on the packet
in the hand opens it, and each further one is a bite (four). The food locker of the living module's galley hands out the same meals.
Its warmer (open the door, click inside, shut the door) has one hot in half a minute, with a chime; out of it, it cools. An empty packet
put back in the rack is a new meal while there is food aboard. A meal is a third of a person's day of food, taken from the stores as it is
eaten, and the crew then use that much less by themselves. Nobody has to eat by hand, and nothing happens to who does not.

**Water.** A click on the drink pouch in the hand is a sip; without weight it squeezes out a drop, and the galley's tap gives off drops too.
They hang and wobble, run together when they meet, and split when poked; a small one close to the eye is drunk. They dry
up in time, and with weight they fall and are gone. The pouch holds ten sips: the tap or its place in the rack fills it.

**The camera** shows on its screen what it sees. With it in the hand a click anywhere takes a photograph; a click on the camera itself lets go of it,
one on its place in the rack puts it back. Zoom out or in as usual: closer than its own lens it follows the eye. Photographs are
saved as `Photos/<ship> <date> <time>.jpg` (1440 x 960); the last six are on the board in the living module, with place and date, and
on the Cabin MFD.

**Music and the call.** An audio panel under the rack, and another under the photo board, plays four pieces: previous, play or stop,
next, softer, louder. The sound comes from the panel it was started on, and through a shut hatch only its low notes do. It needs
the avionics' power and air to carry it; Orbiter's own music waits meanwhile. CALL speaks to the cabin: what the pilot says
fits the flight (seat belts, engines running, weightless, dinner, entry, landing, landed).
The **Cabin MFD** (mode key K) has the same keys, PHO for the photographs, SAF for what is below, and shows the food aboard and the meals.

They are saved with the flight (`AUDIO`, `MEAL`, `SIPS`, `FED`, `PHOTO` lines; drops are not). Channels: `dgv:cabin:<playing, track, volume, call, photos, drops,
drop_size, sips, food>`, `dgv:cabin:meal<1..3>:<bites, open, temp, warmer>`; to set: `dgv:cabin:press` 0 to 5 (the panel's keys in
their order), `dgv:cabin:shoot`. Tests: `Input.DGVComfort`, `Input.DGVComfortLoad`, `Systems.Cabin`.

**Fuses and access panels.** A panel over the airlock's door has the fuses of six circuits (cabin lamps, fan, heater, oxygen supply, living
module, right display), a lamp for each, and four spares. A click pulls a sound fuse, puts a pulled one back, or changes a blown one
for a spare; the spares are made up where the ship lands or docks. ACCESS 2, left of the airlock, and ACCESS 3, on the living module's
rear wall, show the wiring behind them.

**The extinguisher** hangs right of the airlock. In the hand, hold the button to spray; a click on it lets go, one on its bracket
puts it back. It holds 14 seconds of water mist and fills up in its bracket in three minutes. Without weight it pushes back a little.

**Oxygen masks** are over the passengers and, for the pilot, left of the pod. A click on a box lets them all down, or stows them; a
click on a mask puts it on, one on its rim at the bottom of the view takes it off. Its hose is 1.6 m long. On masks the crew breathes the
ship's oxygen, and smoke or bad air does not harm them; low pressure still does.

**Cabin faults** do not occur for now: what causes them is yet to be decided. The ship is ready for these three:

| Fault | What is seen | What helps |
|---|---|---|
| A blown fuse | its load is dead, a red lamp in the fuse panel | a spare |
| Something burns behind an access panel | smoke from its louvres, then all over the cabin | pull its circuit's fuse (fuse panel: heater, ACCESS 2: fan, ACCESS 3: living module), or open the panel and spray for 2.5 s; then change the blown fuse and let the scrubber clear the air |
| A hole in the wall, in space | the hiss, louder when near, and specks drawn to it | the tape from the rack, with a click on the hole |

On the safety page (SAF) MSK works the masks, and it says what is wrong and what to do. None of it would damage the ship: a fire left alone burns
its fuse through after four minutes, a hole empties the cabin in hours. Smoke and thin air harm the crew only with Orbiter's
"System failures" option.

Saved with the flight: `SAFETY`, `OPEN`, `SYS CTRL` and `SYS SMOKE` lines. Channels: `dgv:safety:<fire, fire_level, leak, charge, spares, smoke, smoke_mod,
mask, masks_out, hole_x, .., Access1..3>`; to set, for tests: `dgv:safety:fault` (0 any, 1 fuse, 2 fire, 3 leak), `dgv:safety:Access1`; controls `fuse_<lamps, fan, heater,
gas, module, display>` (0 blown, 1 sound, 2 pulled), `fire_at`, `leak`, `patched`, `mask_drop`, `masks`. Tests: `Input.DGVSafety`, `Input.DGVSafetyLoad`, `Systems.*`.

Channels: `dgv:loose:<pen, torch, tool, tape, drink, camera, meal1, meal2, meal3, ext, capybara>:<x, y, z, out, held>`, `dgv:pod_lamp_l`, `_r`, `dgv:pod_vent_l`, `_r`.

The menu bar keeps out of both; the pointer at the screen's upper edge brings it back. Over Systems, Docking and Reactors
the info boxes in the corners hide too.

### Main

Throttles, hover stabilisation, two displays, attitude programs, flight instruments, RCS mode, gear,
airbrake, trim, brakes, head-up display, lights, clocks and the master warning and caution lights. Everything is worked
with the mouse. Levers go where they are clicked or dragged; a knob, wheel or rotary turns down on its left half and up on
its right (the trim: upper half nose down, lower half nose up). The right button on a main throttle moves only that one,
on a wheel brake both. Left, a wheel brake springs back.

- **MET** runs from the first lift-off, **ELAPSED** is a stopwatch; both are saved with the scenario (`CLOCK`).
- **PARKING BRAKE** is a systems control (`park_brk`) and holds without power.
- The **gear** cannot be raised while the ship stands on its wheels.
- When the **avionics** come on, all lamps light for a second and a half, and the screens test themselves one after another.
- A **master light** goes out when pressed and comes on again with the next alert.
- **Legends** over the displays: RX 1, RX 2, ELEC, HYD, CABIN, DOORS, ICE, PROP. Dark while all is well, amber with a caution, red with a
  warning of their kind (the text is on Systems). DOORS is amber while the nosecone, a hatch to the outside, the bay or the radiator is not shut.
- LIGHTS: landing, navigation, strobe, the docking light, the wing and fin floodlights, the **area lights**, which light the ground 10 to
  15 m about the parked ship (no key of their own; one can be set in the settings), and the cabin's.
- THRUST VECTORING switches it on and off (gimbal control in AUTO; see Engines); GIMBAL PANEL opens the panel of the head-up display.
- HOLD ATT holds the attitude as it is.
- The attitude display also shows the dynamic pressure and the lower hull's temperature. The bars beside the compass: thrust of the main and
  hover engines (the small mark: the lever), hydrogen, RCS propellant.
- With the HUD on DOCK the compass gives way to the **proximity sensors**: the nearest free docking port within 10 km, its distance,
  closing speed, sideways offset and the angle between the ports. The cross is at the outer ring's rim from 4 m of offset on; amber: the
  port is behind.
- APPROACH CAMERA shows the runway ahead on the right display (the APPROACH camera, see below); pressed again, what was there before.
- EXT VIEWER shows the outside cameras on the right display; pressed again, what was there before. (Any display has the page:
  SEL, External Viewer.) In the air with the gear down it opens on the APPROACH camera.

### Systems

The active alerts across the top; buses, battery, valves, pumps, thermal control, life support (with the days that food, water and oxygen
last for those aboard), and every hatch with the pressure on each side of it.

- Red **guards** (also on the Reactors page): the first click lifts the guard, the next works the switch; the right button
  shuts the guard and switches back.
- Sixteen **circuit breakers** (controls `cb_...`): one that is open cuts its loads whatever their switches say, and shows
  as a caution. LIGHTS is one breaker for all lights. AUTO START closes them all.
- AUTO START is the quick start (Alt+Q); MASTER SHUTDOWN, under a guard, switches everything off, on the ground
  or docked only. VOICE CALLOUTS switches the crew's voice off for this ship (`callouts`; the voice's general switch is in Orbiter's settings). LAMP TEST lights every lamp while held.
- PROPELLANT DUMP vents hydrogen while the auxiliary valves have power.
- WINDSHIELD HEAT draws 1.2 kW and warms the windscreen by 45 K. A heated cabin keeps it clear, far
  out with a cold hull too; in a cold one the cabin's moisture ices it over in some four minutes and more, with the caution
  WINDSHIELD ICE from the first of it; warm, it clears in one (`FROST` in the scenario, channels `dgv:frost` 0..1 and `dgv:pane` in K).
- Hover lift is that of all three hover engines at full thrust in the air outside.

### Reactors

For each reactor: state, core temperature, neutron flux, where the heat goes, decay heat, core integrity.

- MODE turns down on its left half and up on its right: OFF, COLD STBY, AUTO, POWER, HOT STBY.
- **SCRAM** stops the reactor. It stays stopped until it is switched OFF and has cooled below the restart interlock.
- **EMERGENCY CORE COOLING** runs hydrogen through the core while held.
- T-START counts down a start; T-LIMIT is the time until the core reaches its derating temperature.
- **ENGINE GIMBAL**: GIMBAL CONTROL in AUTO points the thrust through the centre of mass; in MANUAL the engines stand as set on the gimbal
  panel (see Engines). On the dials the dot is where the engine points (green in AUTO, amber in MANUAL, red without hydraulics), the green
  circle the way through the centre of mass, the white one what is set.
  VECTORING between them: dark while thrust vectoring is off (in MANUAL and without hydraulics too), green while it is on, a lit box while the engines steer.
  The nozzles on the master systems display turn with the yaw, seen from above.
- COUNT RATE AUDIO (`rx_count`): clicks in the cabin, faster with the stronger reactor's neutron flux.

### Docking and bay

- **PULL TO UNDOCK** releases the nose port: hold the mouse button and the red handle swings out about its lower end, 70 degrees in a
  second; at the end of its way the ship undocks, once a pull. A gas strut behind it sets its speed; let go, it draws the handle back
  in, and before the end nothing is released.
- DYNAMIC PRESSURE: above 5 kPa the bay doors do not open.
- The **external viewer** has five cameras: NOSE looks out through the docking tunnel, BELLY straight down (the ship's nose
  is up, with the height above ground), BAY aft through the cargo bay, TAIL between the engines. APPROACH
  (APP on a display) looks ahead and 12 degrees down from under the nose: the runway, with the horizon and the point the
  ship flies to. ZOOM goes to ten times. It
  is one picture, the same on every screen, about 20 times a second, and taken only while a screen shows it (channels
  `dgv:camera`: 0 off, 1 to 5, and `dgv:pictures`: how many were taken). The cameras set their own exposure. They do not show
  volumetric clouds, city buildings, ground plants, stars, smoke or volumetric engine plumes (flames are plain).
- PAYLOAD: the keys 1 to 4 choose a slot (the bay's payloads, numbered from the front as they were loaded; a number stays with
  its payload when another has gone). The display shows the chosen payload's values, and beside the five keys on its right what
  they do; a grey legend cannot be done now, and pressed says why. What is shown and done is the payload's own (`panel` in its
  file, see The payload bay): warp drive (unfold, stop, fold, charge, field, engage, drop out, target), living module (day and night, lights, emergency
  lights), satellite (battery, heater, wheels, radio, camera). LATCHES, for the chosen slot: FIXED, LATCHED, DOORS SHUT (armed) or
  ARMED. ARM needs bay power; RELEASE springs the armed payload out at 0.3 m/s, in flight with the bay doors open. Living module,
  supply pack, hydrogen tank and warp drive are fixed to the ship.

The cabin sounds as its systems run: the cabin pump's and the scrubber's fans run up and down with their power, and fade
with the cabin's air (`Audio.DGVCabin`).

Tests: `Input.DGVPanel` (a control's click target is `vc.<its place in the page's CONTROL table>`, counted
from 100 on Main, 300 on Systems, 500 on Docking, 700 on Reactors, 900 on the strip of page keys).

## Hover stabilisation

Three keys on the panel; the first two are also systems controls (`hov_level`, `hov_vs`, `hov_set` in m/s):

- **LEVEL**: the stick sets the tilt (up to 20 degrees) and the pedals the turn (15 degrees a second); let go, the ship
  levels itself and stops turning, by the RCS. It cancels the moments the air and the engines put on the ship. Above
  1.5 kPa of dynamic pressure the wings fly the ship and LEVEL waits. An attitude program puts it off.
- **HOLD V/S**: the hover engines hold the vertical speed set, whatever the tilt. Touching down in a descent stops them.
  Moving the hover throttle takes it back.
- **HOLD ALT**: Orbiter's own altitude hold. It and HOLD V/S put each other off.

They need the avionics' power. The ship still drifts: nothing holds its place. On Earth the hover engines lift it only
with the tanks well down. Test: `DGVHoverTest`.

## Keys

The keys a new player has; the Orbiter layout's old ones behind them. Settings, Controls changes them, and Tab held shows
them in flight. Everything here has its switch on the panel too: rest the pointer on it for its key.

| Key | Orbiter layout | |
|---|---|---|
| G | G | landing gear |
| 1 / 2 | B / Ctrl+B | airbrake out / in |
| 3 | K | nose cone |
| 4 | Alt+B | bay doors (not above 5 kPa dynamic pressure) |
| 5 | D | radiator (deploy / stow) |
| 6 | Alt+R | retro covers |
| 7, 8 | O, Ctrl+O | outer, inner airlock |
| 9 | U | top hatch |
| Y, Ins | none | hover: hold level, hold vertical speed |
| Alt+B | none | parking brake |
| U | Ctrl+L | landing lights |
| Alt+1 to Alt+5 | Ctrl+N, Ctrl+Y, Alt+L, Ctrl+Alt+L, Alt+K | navigation lights, strobes, docking light, floodlights, cabin light |
| Alt+P | Alt+P | payload window |
| Alt+G | Alt+G | gimbal panel |
| O | Alt+W | out of the seat, and back (from the pilot's seat) |
| Alt+T | Alt+T | checklist |
| Alt+arrows | Ctrl+arrows | look at a console |
| Alt+Q | Alt+Q | quick start (every system on, reactors on at once) |

**The hull's heat.** The skin is followed at 15 points (nose caps, belly, windscreen, top, wing and fin edges, elevons), each by how it
faces the flow and how sharp the hull is there. The outside stands a re-entry from low orbit or a high one: the nose caps and
edges to 2600 °C, the belly to 1800. What lies behind it does not: the docking port, the nose's and the cabin's bulkheads, the gear wells,
the payload bay, the wing roots (650 to 900 °C). They are in the flow when what covers them is gone or a door is open. So a nose petal lost, or
the nosecone open, at entry speed: the docking port burns through in about half a minute, then the nose comes off, then the cabin goes, and the ship with
it (damage model on). Below some Mach 5 it holds.
HULL TEMPERATURE on the Systems page shows the points from above (a square: something behind the skin, in the flow; a cross: gone or burnt through) and
the one nearest its limit; the Systems MFD's HULL page has them all; HULL °C beside the Mach number is the hottest of the outside. HULL
TEMPERATURE is the caution at 82 % of a limit [K], HULL OVERHEAT the warning at 93 %, and the ICE legend over the right display says HULL.
The points and their limits: `Config/Damage/DeltaGliderV.cfg` (from `dgv_struct.py`); in Lua `v:get_heatpoints()`.
Test: `Damage.DGVHeatTest`.

The Systems MFD (mode key E): pages POWER, HEAT, HULL, AIR and ALERTS: POWER (reactors, battery, buses and every
switch, with a cursor), HEAT (node temperatures, radiator), AIR (cabin
pressure, O2, CO2, temperature, O2 store, crew, passengers), ALERTS. Buttons: PG next
page, UP/DN cursor (on AIR: passengers aboard, 0 to 4, on the ground or docked only), TGL toggle the switch under the cursor, QS quick start,
CLD cold and dark (on the ground or docked). The master caution or warning shows on every page. (No
alert sounds yet, so there is no master-caution reset key.)

## Lights and hot engines

The lamps are the hull's (`LAMP[]` in `DgvHull.h`), one circuit each, and light the ground, the ship and other
vessels. Channels `dgv:lamp:<land, dock, flood, area, cabin, bay, well>` give how bright each circuit is (0 to 1).
The cabin's screens are lit while `avionics` has power.

The main engines are actively cooled by their hydrogen, so the nozzles never glow, inside or out. Only the throat and the
chamber above it do: they warm towards 950 K under thrust and cool over a few minutes (`DgvGlow.h`; channels
`dgv:throat_l`, `dgv:throat_r` in K). That is a faint dull red deep in the bell, seen at night and in shadow.

## Starting cold and dark

`Pad (cold and dark)` starts with every switch off. In this order (the
Systems MFD's POWER page, or Lua `v:set_channel("sys:ctrl:<id>", 1)`):

1. `bat`; the ties `tie_a_ess`, `tie_b_ess`, `tie_ab` (the battery powers
   every bus);
2. `avionics`, `hud`, `mfd_l`, `mfd_r`;
3. `o2_reg`, `scrubber`, `cab_pump`, `cabin_heater` (and `lights`, as you like);
4. `rx_pump`, then `rx1` and `rx2`: each takes 240 s to start (RX START);
5. once both are on: `main_valves`, `aux_valves`, `rcs_valves`, `hydraulics`.

The doors, the bay's too, move by the hydraulics: load the ship after step 5.

Or press Alt+Q (QS on the MFD). Either way a scenario saved with no `SYS`
lines starts running.

## The payload bay

The bay counts in five sections of 1 m, 0 the foremost, and takes up to four payloads: living module (3 m, only at the
front, open to the airlock), satellite (2), medium and small crate (2, 1), supply pack (1), hydrogen tank (2). It is empty
by default.

The **payload window** (PAYLOAD BAY on the Docking page, or Alt+P) draws the bay to scale from above and from the side. Landed,
stopped and with the bay doors open, choose a loadout or add payloads from the list (pointed at, one shows where it would go),
drag them along the bay or move them with the buttons, then Apply; until then nothing changes. The balance bar shows the
centre of mass with empty (white) and full tanks (blue) in the range the ship flies well in. A payload that stays aboard or
moves keeps what is left in it; taken off and added anew it is full. Passengers board at once with + and -. Otherwise the
window only shows.

**Unload** puts the selected satellite or crate on the ground beside the ship, 12 m out so that the ship can roll away
(up to eight, first on the left). It stays there, also in a saved scenario, on any ground. What stands within 20 m of a
landed ship with its bay doors open is listed under the drawings and loads into the foremost place it fits. Living module,
tank and supply pack are fixed to the ship.

**The satellite** has ship systems of its own (`Config/DeltaGliderV/Systems/satellite.json`): a 1.6 kWh battery, two wings,
computer, receiver, reaction wheels, heater, radio, camera. In the bay the ship feeds it (200 W from main bus A, bay breaker);
the PAYLOAD section shows its charge and works its switches. A minute after its release its computer folds the wings out (40 s) and
switches wheels, radio and camera on. The wings turn after the sun about their long axis; with the sun along that axis they give nothing,
so turn the satellite. Take it over with F3: the wheels turn it (no thrusters; KILLROT works), its Systems MFD
shows power, heat and alerts and works its switches. Folded, its battery lasts about 14 hours. Like every ship's, its
systems run only while it, or the ship it is aboard, is the one flown. Channels: `sys:...`, `sat:wings` (0 to 1),
`sat:turn`; scenario: `WINGS <out> <turn> <seconds since its release, -1: done>` and `SYS` lines. Another payload gets
systems with the key `systems` in its file; the wings are the satellite mesh's.

**In the living module** (Alt+Left from the passenger's seat, or Cabin view in the payload window): by day two benches and a
table for four, by night the table folds down against the rear wall and four beds come out. The wall panel beside the washroom shows
its air, temperature and the days the supplies last. Its keys, also in the payload window:

| Key | Control | |
|---|---|---|
| DAY / NIGHT | `mod_night` | table up or both beds down (12 s; each by itself: click it); by night the reading lamps burn in place of the ceiling lamps |
| LIGHTS | `mod_light` | the module's lamps; they need its supply (`module_env`: main bus A, bay breaker) |
| EMER | `mod_emer` | red emergency lamps on a battery of their own: they burn with the ship dark (the battery does not run down) |


- Each payload is a vessel of its own, attached in the bay (class `DGV_<id>`, name `<ship>-<id>`). Its mass and inertia
  count in the ship's flight, and it moves the centre of mass the aerodynamics turn about.
- Scenario: `PAYLOAD <id> <section> ...`, for example `PAYLOAD living_module 0 supply_pack 3`. The vessels are made if the
  scenario does not have them. A line that does not fit is refused as a whole (see Orbiter.log).
- What they hold goes into the ship's own tanks as those empty: oxygen and food from the supply pack, food from the living
  module, hydrogen at 10 kg/s from the tank (full thrust burns 8). Their mass falls with it. A payload that stays aboard
  when the load is changed keeps what is left in it. Saved as `PAYLOAD_LEFT <section> <food> <oxygen> <hydrogen>`.
- The living module's air (8.4 m³) joins the cabin's; its fan mixes the two while the bay breaker is closed (250 W).
- The ship itself carries food and water for 4 person days. Nothing happens to the crew when it runs out;
  `dgv:supplies` gives the days left (food or oxygen, whichever ends first).
- The load changes only while the ship stands landed with the bay doors open (from Lua, `v:do_action("payload:<as the
  line>")`, `payload:EMPTY` to clear it). `arm:<key>` and `release:<key>` work the cargo keys.
- Loading and boarding are recorded by the flight recorder (events `PAYLOAD <id> <section> <section before, -1: new> ...` and
  `CREW <people>`) and played back.
- On the ground: `set_down:<key>` and `take_up:<vessel name>`, `dgv:nearby` (how many can be taken up); recorded as
  `PAYLOAD_DOWN <section> <x> <z>` and `PAYLOAD_UP <vessel name>`.
- Action `window:payload` opens or shuts the window (channel `dgv:payload_window`).
- The module's own channel `dgv:night` (on the vessel `<ship>-living_module`): 0 day, 1 night, between while it changes.
- Channels: `dgv:payload` (kg), `dgv:payloads` (how many), `dgv:cg` (the centre of mass, z in m).
- Every load the bay can hold takes off and lands on the control surfaces alone: the heaviest is 4950 kg, the centre of mass
  stays between z -1.26 and -0.60 (`Scenario.DGVPayloadFlightTest`; -0.62 was flown before the bay's tank fed the ship,
  since then hydrogen moves aft during the take-off run and it leaves the ground at -0.75).
- A new payload: `Config/DeltaGliderV/Payloads/<id>.json` (sizes, mass, contents, its drawing), a class file
  `Config/Vessels/DGV_<id>.cfg` like the others and a mesh. `Systems.PayloadBay` checks the file and every combination.
- **`panel`**, in a payload's file: what it shows and does on the cockpit's PAYLOAD section. No code is needed for what the ship or
  the payload's systems already offer; a payload with a vessel class of its own answers its own names (`VMSG_CHANNEL_GET`,
  `VMSG_ACTION`). A channel or action is asked of the payload, with `ship:` before it of the ship.
  - `status`, up to 12 lines, of which the display shows the first 5 that are on: `label`, `channel`; the value is shown as `value * scale + offset` with `digits` and `unit`, with a bar if
    `full` (the shown value of a full one) is given, or as `names[value]`. `text` in place of `channel`: a text
    of the ship's or the payload's (`ship:warp:target`). `when`, a channel: the line is shown while it is over 0. `caution`, a channel:
    over 0 the value is amber. Its hydrogen, oxygen, food and mass are added by themselves.
  - `keys`, up to 5: `label` and `action`; `lit` and `ready`, channels (over 0: the key's light is on; it can be done now). Several labels
    in a list: `by` is the channel that picks one.

```json
"panel": {
 "status": [{"label": "BATTERY", "channel": "sys:bat:bat", "scale": 100, "unit": "%", "full": 100}],
 "keys": [{"label": "RADIO", "action": "toggle:radio", "lit": "sys:ctrl:radio"},
          {"label": ["OPEN", "SHUT"], "by": "my:door", "action": "my:door"}]
}
```
- Actions `payload_slot:<1 to 4>` and `payload_key:<1 to 5>` do what the section's keys do (channel `dgv:payload_slot`).

### The warp drive

`warp_drive`, 4900 kg, takes the whole bay. A mast and two struts carry a ring of 24 links, 21.4 m wide and 10.6 m high, that
unfolds round the ship: the mast lifts and turns two stacks of 12 links, which stay upright under the hub; the top link of each runs
out on rollers, the next rises into its place and hooks onto it, till the two ends meet below the ship. Four flywheels hold 100 MJ. With the ring closed and its field up the drive carries the ship to a planet or moon of the
Solar System, faster than light between them.
Demo: Scenarios, DeltaGlider V, Warp drive. (Full tanks, in the part of the orbit from which Mars takes about 12 km/s.)

#### A trip

1. Unfold the ring, charge the flywheels, bring the field up.
2. In the payload window (Alt+P) choose the **target**. The window then shows the trip's time, the lowest point over the target
   with the burn flown, the **arrival burn** into orbit there, the **delta-v left** in the ship, and when in the present orbit the
   burn is least. The burn is amber if the ship cannot make it. That is advice: the drive goes all the same.
3. **Engage.** The field turns the nose into the course, then carries the ship: the Moon takes about 1 min 45 s, Mars and even Neptune
   about 4. Target, distance, time left and speed stand at the top of the picture in every view; the way is drawn on the map.
   **Drop out** ends it at any moment.
4. At the drop-out point it lets go and the field falls by itself. **Plan arrival burn** sets a manoeuvre node at the lowest
   point; fold the ring, and burn (the map's burn autopilot will do). There is time for the fold, two minutes more and half the burn.
   Small moons that no orbit holds about (Phobos, Deimos): the burn brings the ship to rest beside them.

- **The ship keeps its velocity** relative to the Sun: at the drop-out it is the one it had when the field took it. So the arrival burn
  depends on where in its orbit the ship engages: at Mars from a low Earth orbit by some 15 km/s. Nothing is felt on board, and the
  clocks run on: this is not relativistic flight, and has nothing to do with the Relativistic Travel MFD.
- Speed follows the distance to the nearest large body: slow beside a planet, tens to hundreds of times light speed far from all. The course keeps
  3 radii from planets and large moons and 0.15 AU from the Sun; to a goal closer in (an inner moon) never nearer than the planet's air and rings.
- The lowest point is that of the burn as it is flown: long, in one direction, the ship growing lighter. The pass is aimed so much higher that
  neither the burn nor the orbit it ends in comes below the safe height (5% of the radius, at least 20 km, above the air), nor at Saturn and Uranus within
  the rings. Where there is no such way, engage is refused: *no safe approach*.
- Under way it takes 18 MJ a minute. Engage is refused if the charge will not last, without a target, docked, in the air or lower than 3% of the
  body's radius, and nearer the target than the drop-out could be.
- Under way the ring does not fold and the flywheels do not charge: drop out first.
- Ring trouble or empty flywheels drop the ship out where it is, with its own velocity.
- Time acceleration is held to 10× under way. A trip is saved and goes on after loading; the flight recorder and instant replay keep it.

- **PAYLOAD section** (Docking page): state, ring, target, burn, flywheels, field; under way target, distance, time left, speed.
  UNFOLD / STOP / FOLD, CHARGE, FIELD, ENGAGE / DROP OUT, TARGET (opens the payload window).
- **Payload window** (Alt+P): what it does, the flywheels' charge, and Unfold / Stop / Fold, Charge, Field up / Field down, and the trip. What is missing
  for the next step is named below them, with the button that puts it right: bay power, bay doors, radiator. In Settings, Controls: Warp ring (unfold, stop, turn back), Warp drive: charge, Warp field,
  Warp drive: engage or drop out; they have no keys at first.
- It unfolds in space only (above 1 km, next to no dynamic pressure), undocked, bay doors open, radiator out, engines off, on bay power.
  134 s each way in simulated time; it can be stopped and turned back anywhere.
- While any of it stands outside: main, hover and retro engines give nothing, bay doors and radiator do not close, the docking port takes
  nobody. The RCS works. (Its jets do not harm the ring.)
- The ring, mast, stores and booms collide with other vessels and with buildings, as far out as they are at the time. A light knock
  pushes the ship; a hard one tears the whole drive loose at its attachment (single links do not break off).
- Charging takes what the reactors have left after everything else, 20 kW at most, 95% of it stored: about 1.5 hours. The rest
  is heat in the coolant loop. Nothing comes from the battery.
- The field needs full flywheels and the closed ring; it rises in 20 s and falls in 12. Standing, it uses none of the charge.
- Trouble (a part of the ship lost, the ring damaged, more than 20 Pa of air, the bay doors not open; no bay power while the field is up)
  brings the field down in 4 s and raises WARP DRIVE. The ring can still be folded, and must be before it is used again.
  Above 500 Pa it is torn off.
- States (`dgv:warp:state`): 0 stowed, 1 unfolding, 2 unfolded, 3 charging, 4 ready, 5 field up, 6 field collapsing, 7 fault, 8 folding,
  9 stopped, 10 at warp. Also `dgv:warp:way` (0 stowed, 1 closed), `:field` (0..1), `:energy` (0..1), `:trouble` (0 none, 1 damage, 2 air, 3 doors,
  4 power).
- The trip's channels (`dgv:warp:`): `phase` (0 none, 1 turning, 2 under way), `arrived`, `distance` (m), `left` (s), `speed` (m/s), `progress` (0..1);
  its plan: `time` (s), `height` (m, the lowest with the burn flown), `pass_height` (m, without it), `match` (1: to rest beside the body), `pass` (s from the drop-out to the lowest point), `burn`, `dv` (m/s), `best_in` (s), `best_burn` (m/s),
  `can_go`, `short` (the burn is more than the ship has).
- Actions: `warp_target:<name>`, `toggle:wd_go` (engage, drop out), `warp_burn` (the manoeuvre node).
- Orders: channels `sys:ctrl:wd_unfold`, `wd_hold`, `wd_charge`, `wd_field` (0 or 1; refused with the reason in a message) and
  actions `toggle:wd_...`. The flight recorder keeps them.
- The arrival burn is aimed for its own length, so that it ends near a circle; the map draws it, and the orbit after it, as it is flown.
- The arrival burn's node is about the target, whatever the ship's reference body: `MNODE ... REF <body>` in a scenario.
- Scenario: `WARPDRIVE <way> <field> <trouble>`, `SYS ACC warp <J>`, `WARPTARGET <name>`; the core's `WARP ...` while a trip is on; the payload's own line
  `RING <way> <broken>`.
- **The look**: the field is a lens. Seen from outside, the stars, the Milky Way, the Sun, planets and moons behind the ship are bent round it, and a
  planet shows a second time within it; the ship, its ring and all that is near are not. It comes up and goes down with the field, and grows
  with the speed. From a seat the sky crowds together ahead, the more the faster, and above light speed it is dark aft: no light from there catches the ship up.
  With the HUD on, a box marks the trip's target where it is seen; a target in the dark, on the side it lies.
  The ring's light grows with its work. Settings, Graphics, **Warp field** turns the bending off; it is not there with MSAA, in the picture of a
  camera on an MFD, or while the sky is bent by a black hole or by relativistic speed.
  How it works: `OVP/VulkanClient/WarpField.h`, `Src/Orbiter/WarpLens.h`; any ship can have it (`oapiSetWarpField`). In tests
  `ORBITER_VK_WARPFIELD=0` is off, `ORBITER_VK_WARP_SPEED=<c>` draws it for that speed, `ORBITER_VK_WARP_FACE=<pixels>` sets the size of the planets' pictures,
  `ORBITER_VK_WARP_BEND=0` bends nothing (to compare the pictures with the planet drawn directly), `ORBITER_VK_WARP_MEMORY=<MB>` lets it have no more than that.
  Its memory (about 180 MB, from a seat beside a planet some 50 to 80 MB more) is taken when a field first comes up; where there is none, the sky stays unbent.
- The motion is the core's, for any ship: `Src/Orbiter/WarpPath` (speed, course, drop-out point; no Orbiter in it), `WarpFlight` (a vessel's
  trip), and `oapiWarpPlan`, `oapiWarpPlanAhead` (without holding up the frame), `oapiWarpEngage`, `oapiWarpDrop`, `oapiGetWarpState`, `oapiWarpPlanBurn`.
- `DgvWarpDrive` is what the ring and its field do (no Orbiter in it), `DgvWarpTrip` the trip's target, readouts and orders, `DgvWarpRing` how it moves and shines; the flywheels are an accumulator of the ship's
  systems (`Doc/Systems.md`). Tests: `DGV.WarpDrive`, `Scenario.DGVRingTest` → `DGVRingLoadTest`, `DGVRingRecordTest` → `DGVRingPlaybackTest`,
  `DGVRingHitTest` (collisions); the trips: `Warp.Path`, the look: `Warp.Lens`, `Scenario.DGVWarpTripTest` → `DGVWarpTripLoadTest`, `DGVWarpTurnLoadTest`,
  `DGVWarpTripRecordTest` → `DGVWarpTripPlaybackTest`, `DGVWarpArrivalTest` (the burns flown at the Moon, Phobos and Saturn), `Input.DGVWarpReplay`.

## The airlock to the bay

Behind the cabin's rear door lies the airlock's chamber (3 m³), behind that the bay. Both doors draw back into the chamber
and slide aside; look round from a passenger's seat, or down into the open bay, to see them. The switches AIRLOCK INNER and
AIRLOCK OUTER work them: OPEN first evens out the pressure on both sides, then the door opens (3 s).

- The second door is refused while the first is open and the outer one leads to space or thin air ("Airlock: shut the inner
  door first"). In air of the cabin's pressure, or with the living module behind the outer door, both may stand open.
- With the living module aboard both doors open by themselves, so that its air joins the cabin's; taken off, the outer shuts.
- The advisories AIRLOCK INNER OPEN and AIRLOCK OUTER OPEN say what stands open. In space a cycle costs the chamber's air:
  the cabin falls to about 75 kPa as it fills the chamber again, until the O2 / N2 regulator has made it good.
- Channels `dgv:lock_inner`, `dgv:lock_outer` (0 shut .. 1 open), `sys:press:airlock` (Pa); actions `toggle:inner_valve`,
  `toggle:outer_valve`. The rules: `Src/Systems/Airlock.h`.

## The airlock in the nose

For work outside. Between the cabin's front wall and the docking ring lies a chamber of 2.6 m³ (with the ring out). The way in is
the round hatch behind the instrument panel, over the lowered deck at the pilot's feet; it swings up under the chamber's roof. The
way out is the docking port's own hatch: eight petals that open outwards, 0.7 m wide. Two lockers in its sides hold a soft suit each.

1. Open the nosecone (K, or its lever on the Docking page) and wait until it is fully open.
2. NOSE LOCK INNER (Systems) opens the inner hatch: in; shut it again.
3. NOSE LOCK OUTER, under its guard: the valve lets the chamber's air out, then the hatch opens.

- The outer hatch is refused while a vessel is docked, the nosecone is not open, or the inner hatch is open to space or thin air. The
  nosecone stays open as long as the outer hatch does.
- A trip costs the chamber's air, about 3 kg. The O2 / N2 REGULATOR fills the cabin up again from the oxygen store and from 32 kg of
  nitrogen, enough for about three fillings of the whole cabin or thirteen trips.
- **CABIN VENT** (Systems page, under a guard) is the way out if the airlock cannot be used: it lets out all the cabin's air. The crew
  put their suits on first and take them off when the cabin can be breathed in again, about ten minutes after the vent is shut. There
  are two suits: with more people aboard it is refused, unless the living module is there for the others to wait in. The airlock's inner
  door has to be shut.
- Channels `dgv:nose_inner`, `dgv:nose_outer` (0 shut .. 1 open), `sys:press:nose`, `sys:store:n2`; actions `toggle:nose_in`,
  `toggle:nose_out`, `toggle:cab_vent`.

## The System failures option

Off (the default, "Warnings only"): the systems warn but the crew is never
harmed. On ("Full"): bad air or temperature in the
cabin impairs, then incapacitates the crew; an incapacitated crew ends the
flight: thrust, keys, the MFD's buttons and every switch are refused and a
banner says why ("Crew incapacitated: Cabin CO2 reached 4.0 kPa. Flight over.
Load a save to continue."). Example: with the scrubber off, CO2 reaches the
incapacitating 4 kPa after about 15 hours with the pilot alone, about 3 with four passengers; the crew is incapacitated two
minutes later.

## Scenario lines

Besides the usual vessel lines: `GEAR`, `NOSECONE`, `HATCH`, `RCOVER`,
`RADIATOR`, `AIRBRAKE` `<position 0..1> <target 0|1>` (doors mid-travel carry
on moving), and the systems' `SYS …` lines (`Doc/Systems.md`, Save lines).
`SYS CREW <people> 0 0 0 0` sets how many breathe: the pilot and the passengers (1 to 5; without it the pilot alone).
Tanks not listed in `PRPLEVEL` start empty (Orbiter's rule).

## Channels and actions (Lua, tests, the playtest skill)

`dgv:gear`, `dgv:nose`, `dgv:hatch`, `dgv:rcover`, `dgv:radiator`, `dgv:brake`:
positions 0..1 (set 0/1 to command them); `dgv:strut_n`, `_l`, `_r`: how far the struts are in [m], `dgv:wheel_n`, `_l`, `_r`: the wheels' speed [rad/s]; `dgv:passengers`: 0 to 4 (set on the ground or docked); `dgv:locked`: 1 when the crew is
incapacitated; `dgv:view`: the cockpit view (5 the seat, 6 a passenger's, 7 the module, 8 out of the seat), `dgv:eye_x`, `_y`, `_z`:
the eye in the ship's frame, `dgv:on_foot`; `on:<id>` and `at:<id>` (0..1): what a thing in the cabin was last told and how far it
is (`BedR`, `BedL`, `Table`, `Tap`, `Read0` to `Read3`, `CupA`, `CupB`, `Book`, and the names in `DgvPayloadMesh.h` and `DgvLockerMesh.h`
MOVE), action `use:<id>` as a click on it; and every `sys:*` channel and action of the systems host
(`Doc/Systems.md`, SystemsHost).

## Tests

`Scenario.DGVFlightTest` (take-off, gear, radiator refused at speed, hover,
nose cone), `DGVThrustTest` (reactors drive the engines), `DGVBusLossTest`
(valves and hydraulics on their buses), `DGVQuickStartTest`,
`DGVFailuresTest` / `DGVFailuresOnTest`, `DGVSaveTest` → `DGVLoadTest`,
`DGVRecordTest` → `DGVPlaybackTest`, `DGVWarpTest` (four days at 10 000×).
Engine-level: `Systems.Reactor`, `Systems.LongRun "[reactor]"` (on
`Tests/Systems/dgv_nuclear.json`, the same systems).
Moving about: `Person.Mover`, `Person.Cabin` (the shipped meshes: every room can be reached, floating and on foot, and nothing leaks
out), `Input.DGVCabin` (keys and clicks in the game).
