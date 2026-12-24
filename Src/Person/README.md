# Person: moving about in first person

Used by the DeltaGlider V to move about its cabin (`Src/Vessel/DeltaGliderV/DgvRoam`). Nothing in here knows a ship.

| File | What |
|---|---|
| `Solids` | bodies of triangles with places that change (doors); `Space`: the two questions a mover asks (a ray, a ball) |
| `Mover` | a head that floats, or walks with a body under it: steps, climbing, stooping under low ceilings. Takes a `Wish`, gives `Eye ()` |
| `Loose` | small things that fly, tumble, bounce, hang on a cord or are held, in a frame that speeds up and turns (`Field`) |
| `Things` | boxes on bodies that can be used, found by a ray within reach |

The user (a ship) fills `Solids` from its meshes, moves the doors, turns keys into a `Wish`, puts the camera at the eye and
acts on a thing's id. What a larger mode would add: another `Space` (terrain, a second ship, both together) and
`Mover::Into` to pass from one frame to the next; other makers of wishes (a gamepad, a script); more things. The frame's y
is up: a frame on a planet's surface is turned so, not the mover.
