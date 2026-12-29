# Controls

One table of functions and keys for the game and its ships, and the flying that belongs to it. Pure C++, no Orbiter;
the game's side of it is `Src/Orbiter/ControlsHost` (what a key does now, what the ship is told) and `ControlsUI` (the settings page, the key sheet, this ship's keys while Tab is held).

| File | What |
|---|---|
| `Config/Controls/Functions.cfg` | Every function with its label, group, place and the keys of both layouts, Kerbal (default) and Orbiter. **To change a key, change it here only.** CMake builds a copy into the program, for a missing or broken file |
| `Config/Vessels/<class>.controls` | Which functions a ship has, and how it is told: the key it knows today, a recorder event, an action or a channel; the ship's own word for it, its state, and functions of its own |
| `Controls.cfg` (the player's, written by `Table::Write`) | The layout and the keys that differ from it |
| `Keys`, `Table` | Keys as text; the table: clashes, exchange, reset, old `keymap.cfg`, and which function a key means at this moment |
| `Flight` | Held functions to levels; attitude hold |

Rules

- Two functions clash if they can be in force at the same moment in the same ship. Out of the seat and on the map their own functions win.
- A modifier that is a function's key itself (Shift and Ctrl, the Kerbal throttle) does not count as one for the other keys.
- A layout with a key for `rcs_mode` keeps turning and moving apart by the RCS mode; one without has both at once.
- A line that cannot be read is left out and reported as a finding, never an error for the player.

A ship's file

    gear       | key G | state channel dgv:gear        one press of the key the ship knows
    pods_up    | held Ctrl+Num 0                       as long as the function is held
    retro_doors| event RCOVER CLOSE OPEN | state anim 5   the word for each state, from 0 to 1
    lights     | action toggle:lights                  VMSG_ACTION
    brakes     | none                                  what every ship has, but not this one
    + laser    | Laser | Alt+Z | Ctrl+Z | key L        a function of its own: label, Kerbal key, Orbiter key

Texts name a key by its function: `{gear}` in a scenario's description, `oapiFunctionKey ("gear")` in a module, `oapi.function_key` in Lua.
Scripts and their simulated keys always use the Orbiter layout as delivered. `ORBITER_KEYS=Kerbal` or `Orbiter` starts with that layout
and leaves the player's `Controls.cfg` alone (the input tests).

Tests: `Tests/Input/Keys.input`; `Tests/Controls`. `reactions.py record <file>` notes what each stock ship does at every key, `compare` finds what has changed.
