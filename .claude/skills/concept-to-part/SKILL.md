---
name: concept-to-part
description: Use when the user wants a new PartKit part (engine, tank, fitting) designed from concept art - "show me concept options", "make a part like X's", picking a Gemini concept and building it procedurally - or when continuing such a part after a concept pick, a turnaround sheet, or a look review.
---

# Concept art to kit part

Gemini draws options; the user picks; the part is **built procedurally** in Utils/PartKit with the
art as a reference. The art is never the geometry (image-to-3D lost to the procedural kit). Tools:
`Utils/ConceptArt/README.md`. Worked example: the Hall thruster (`engine_hall`; outputs in
`out/concept/hall_thruster/`, plan `docs/superpowers/plans/2026-12-13-concept-art-thruster.md`).

## The stages and the user's gates

| # | Stage | Ends with |
|---|---|---|
| 1 | Scope: what it does in the sim (flyable only? new family/propellant? Real and Future numbers?) | user's answers |
| 2 | Brief + style render + round of 6 + gallery page | **Gate: user picks a number (+ notes)** |
| 3 | Turnaround of the pick (front/side/back), with the kit's mount written into the notes | **Gate: user approves or one redraw** |
| 4 | Data first (family, propellant, tech.json, choice lists) by TDD in `Tests/Creator.Kit.cpp` | tests green |
| 5 | Builder `Utils/PartKit/parts/<type>.py`, GPU previews, CPU build, `part_check`, bin picture | `part_check` 0 failed |
| 6 | Review sheet: art / game render / Blender views + a departures table, published | **Gate: user approves look** |
| 7 | Flyable check: Creator.Kit numbers + a scenario test ship (`Scenarios/Tests`, `Script/Tests`) | ctest green |

Never cross a gate on your own. Between gates, work without check-ins.

## Commands (repo root)

```bash
B=out/build/linux-x64-headless-release           # the build tree (partshow's default out/build/rel does not exist)
O=$PWD/out/concept/<name>                         # ABSOLUTE: a relative --out crashes Orbiter at its log (exit 139)
out/assetvenv/bin/python Utils/PartKit/partshow.py part <nearest kit mesh> --views hangar --lit --build $B --out $O/show
python3 Utils/ConceptArt/concepts.py round $O/round1 --brief $O/brief.json --style $O/style.png
python3 Utils/ConceptArt/concepts.py gallery $O/round1 --title "..."
python3 Utils/ConceptArt/concepts.py turnaround $O/turnaround --pick $O/round1/NN.png --notes "..." --proportions "..."
PROP_FAST=1 out/assetvenv/bin/python Utils/PartKit/partkit.py build <type> --device gpu --out $SCRATCH/prev --blend $SCRATCH/blend
out/assetvenv/bin/python Utils/PartKit/partkit.py build <type>        # CPU, into the tree (needs out/partkit-src: partkit.py fetch)
python3 Utils/PartKit/part_check.py <type>
out/assetvenv/bin/python Utils/PartKit/partshow.py tiles <mesh> --build $B --out $O/review   # the bin picture
out/assetvenv/bin/python Utils/PartKit/reviewsheet.py $O/review/spec.json $O/review/review.jpg
cmake --build $B --target Creator.Kit -j8 && $B/Creator.Kit "[<tag>]"   # the binary is $B/Creator.Kit (not $B/Tests/)
```

A new kind of part may need model code, not only data: check how `KitModel.cpp` treats its group
(e.g. every `rcs` jet burns `attitude` with the level's attitude numbers) before promising numbers.

Gemini: `gemini-3-pro-image`, ~15 s and ~$0.13 an image (a round of 6 ~ $0.80). The key is read
only from `$GEMINI_KEY_FILE` (default `~/.config/gemini_key`) by `gemini_image.py`: never print it,
never put it on a command line. Concept work stays in `out/` (git-ignored).

## Turnaround notes

The concept is drawn free of kit rules; the notes bring it in: say what to remove (a gimbal fork, a
pedestal), how it mounts (inline on its axis to a bolted ring; stack nodes end in the standard
joint ring, ladder 0.6/0.9/1.3/2.0/3.0/4.0/5.0 m), and proportions in metres. Ask the user about
real-hardware features the art got wrong (the Hall art drew one channel; the user chose two).

## Building pitfalls (each one happened)

| Symptom | Cause / fix |
|---|---|
| A patch bakes black | `pp.skin_plate` is mapped for shared tiling materials, not baked zones: use a partial `pl.lathe (..., a0=, a1=)` |
| Every gold foil black; machined metal streaky | ambientCG palette PNGs read as indices; fixed in `mattex.cc0` (test_mattex.py). If a base looks wrong, check `out/partkit-work/mat/<base>.png` before blaming the bake |
| Can't see the face (engines stand on their node, face down) | Render the `--blend` file in Blender: hide `high.*`, put the sheet DDS on `atlas`, camera from below; the part's axis is Blender's Y |
| `part_check` fails a rule that does not fit the new kind (thrust/weight 20-200 for a 0.001 thruster) | Make the rule family-aware with a unit test; keep the old range for the old families; run part_check on the whole kit |
| A photo reference 404s | REFS must be verified ids (images-api.nasa.gov `search?nasa_id=`); never write an id from memory |
| Body and mount disagree with the art | The kit wins (joint ring, ladder); keep the art's silhouette by scaling the body; list it as a departure |

## Flyable-check pitfalls

- `kit::FeedEngines` rewrites a tank's propellant to what the engine needs: a feed test that calls it
  passes with the wrong propellant. Use `kit::Rewire` only, and mutate the propellant once to see it fail.
- A test ship with one surface tank puts the centre of mass off the thrust line: the burn spins it and
  delta-v comes out a few % of expected. Mount tanks/panels in opposite pairs (`"sym"`).
- Measure in-orbit delta-v against an unfired twin 20 m across the track (gravity cancels); compare to
  the rocket equation; propellant used vs thrust x t / (Isp g0).
- Test ships: `Tests/Kit/<Ship>/hand.def` + the list in Creator.Kit's `[m2a]` test, written by
  `CREATOR_KIT_SHIPS=write Creator.Kit "[m2a]"`; add the vessel.def to Tests/CMakeLists.txt's copy list.
- Catch2 names: no leading `[` and no commas in a TEST_CASE name (they parse as filters).
- Full ctest only serially (never `-j`: Orbiter.cfg clobber).

## Review sheet

Rows: the art (concept + turnaround) / in the game (hangar, side, `--lit`) / Blender (face, side,
back). Under it a table: departure | why (kit rule, budget, user's call). Publish it privately and ask
for approval or changes; changes loop to stage 5.
