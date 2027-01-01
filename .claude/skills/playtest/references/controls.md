# Orbiter controls for playtesting

Key names are SDL's, as `orbctl.py key/hold` take them. These are the
keys a new player has (the Kerbal layout); all of them:
`Config/Controls/Functions.cfg`; in the game `alt+F1`, or `Tab` held for
this ship's. `ORBITER_KEYS=Orbiter` before `orbctl.py start` gives the old
layout.

## Contents
- Views and interface
- Engines and attitude
- Autopilots (nav modes)
- Delta-glider specific
- Flying common tasks
- Reading the instruments

## Views and interface

| Key | Does |
| --- | --- |
| `C` | cockpit / external view |
| `V`, `alt+V` | external camera mode: Auto, Free, Orbital, Chase, Locked, Flyby (and back) |
| `F8` | cockpit mode: glass cockpit, 2D panel, virtual cockpit (DG-V: glass cockpit, pilot's seat) |
| `` ` `` | view reset (cockpit: look forward; external: behind the vessel) |
| arrow keys | cockpit: look around; external: orbit the camera |
| `alt+Left/Right/Up/Down` | cockpit: switch panels |
| `Keypad +` / `Keypad -` | external: camera closer / farther |
| `alt+=` / `alt+-` | zoom in / out (field of view) |
| `alt+C` | Camera window |
| `F3`, `[`, `]` | ships: list, previous, next |
| `F6` Settings; `F7` base builder; `F11` replay; `M` map view; `F10` main menu | |
| `Escape` | close the focused dialog, else the flight menu (pause, settings, quit) |
| `P` | pause; `.` / `,` increase / decrease time warp, `/` real time |
| `F5` / `F9` held 0.7 s | quicksave / quickload |
| `F2` | HUD on/off; `alt+H` HUD mode (orbit, surface, docking); `alt+R` HUD reference |
| `Tab` (held) | this ship's keys, lit while pressed |
| `alt+F1` | keyboard shortcuts |

Mouse: right-drag turns the camera (external: about the target);
wheel: camera distance (external) or zoom (cockpit); `alt`+wheel: field
of view in external views. In `orbctl`: `drag A B` is a left-button drag;
for a right-drag use `down right`, `move`..., `up right` via `run`.

## Engines and attitude

| Key | Does |
| --- | --- |
| `Left Shift` / `Left Ctrl` (`hold`) | main throttle up / down; it stays where you leave it |
| `Z` / `X` | full main thrust / main and retro off |
| `Home` / `End` | retro thrust up / down (hold) |
| `PageUp` / `PageDown` | hover thrust up / down (hold) |
| `W` / `S` | nose down / up; also the elevators in the air |
| `A` / `D` | roll left / right (also the ailerons) |
| `Q` / `E` | yaw left / right |
| `H` / `N`, `J` / `L`, `K` / `I` | move forward / back, left / right, up / down, at the same time as turning |
| `R` | RCS on/off |
| `CapsLock` | fine control |
| `T` | hold attitude (RCS) |
| `alt+S` / `alt+W` | elevator trim up / down |
| `B` | wheel brakes (hold) |

Hold attitude keys for a number of frames (`hold S 15` = half a
second of pitch-up input). In the atmosphere the control surfaces act
only once there is airspeed.

## Autopilots (nav modes)

| Key | Mode |
| --- | --- |
| `alt+L` | level with the horizon (wings level, nose on the horizon) |
| `alt+A` | hold altitude (hover engines) |
| `=` / `-` | prograde / retrograde |
| `;` / `'` | orbit normal / antinormal |
| `T` | hold attitude; "stop rotation" has no key |

`state` lists the active ones under `vessel.navmodes`. Press the key again
to turn a mode off.

## Delta-glider specific

| Key | Does |
| --- | --- |
| `G` | landing gear up / down |
| `1` / `2` | airbrake out / in |
| `3` | nose cone (docking port cover) open / close |
| `5` | radiator |
| `7` / `8` | outer / inner airlock |
| `9` | top hatch |
| `alt+PageUp` / `alt+PageDown` | scramjet thrust up / down |

The glass cockpit's MFDs: bottom buttons `@mfd0.btn12` PWR, `btn13` SEL
(mode list), `btn14` MNU; side buttons `btn0`-`btn11` (left column 0-5,
right 6-11). Right MFD: `mfd1.*`. `eval "oapi.get_mfdmode (0)"` reads the
mode (1 Orbit, 2 Surface, 3 Map, ...).

## Flying common tasks

**Take off (delta-glider on a runway):** full main thrust
(`Z`),
wait until airspeed passes about 100 m/s (`state`), pitch up gently
(`hold S 10`, look, repeat) to about 10-15 degrees, gear up
(`G`) once climbing. Check pitch and vertical speed every second or two.

**Climb and level off:** pitch for a steady positive `vspeed`; near the
target altitude, ease the pitch down and reduce thrust; `alt+L` levels the
wings and the nose.

**Hover and land vertically (glider or a lander, airless bodies):**
hover thrust with `PageUp` / `PageDown` held a few frames at a time,
watching `vspeed`: descend at a few m/s, slower close to the ground; `alt+A`
holds the altitude. Gear down (`G`) before touchdown. Touchdown is
`vessel.landed == true`.

**Runway landing:** line up, descend at 3-5 degrees, speed around
100-150 m/s near the ground, flare a little before touchdown, kill thrust,
wheel brakes (`B` held).

**To orbit (delta-glider from a runway):** climb steeply (30+ degrees)
through the atmosphere on full main thrust, ease towards the horizon
above about 30 km, keep thrust until the apoapsis (Orbit MFD) reaches the
target, coast to it (time acceleration `.`), burn prograde (`=` then full
thrust) to raise the periapsis. Takes many minutes of game time: use time
acceleration while coasting, and expect to need patience; say how far you
got.

**Docking:** the Docking MFD and HUD docking mode (`alt+H`) guide the
approach; translation RCS (keys above) moves the
vessel without turning it. Close in under 0.5 m/s at the port (faster, or
misaligned, is refused with a notification: "Docking refused: closing at
... (limit 0.50)"). `alt+U` undocks.

## Reading the instruments

- `state` gives the numbers a player reads off the HUD and MFDs; compare
  them with what the screenshot shows (a disagreement is a finding).
- HUD modes (`alt+H`): surface (altitude, airspeed, pitch ladder), orbit
  (prograde marker), docking.
- Units: altitude m, speeds m/s, angles degrees, propellant kg; `simt`
  seconds since the scenario started.
