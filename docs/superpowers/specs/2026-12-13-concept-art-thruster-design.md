# Concept art to kit part: electric thruster (and the skill that comes out of it)

Date: 2026-12-13. Status: approved by the user 2026-12-13.

## Intent

The user wants a repeatable way to design new game assets visually: Gemini draws
concept options, the user picks one, Claude builds it procedurally with the chosen
art as the reference. The image-to-3D trials (same day) showed that generated meshes
lose to the procedural kit on interfaces and thin detail, so the art is a *reference*,
never the geometry.

This trial runs the loop once, end to end, on a real part, and turns what it teaches
into a project skill so the next design follows the same path.

The part: an electric (Hall-effect) thruster in the spirit of K2 Space's 20 kW,
krypton-fed, dual-channel Hall thruster (reported: over 1 N, throttle over 50:1).
Generic hardware: no K2 name, logo or branding anywhere.

## Goals

- A concept round and a turnaround round with Gemini, picked by the user from a
  gallery page.
- A new PartKit engine part built from the turnaround, matching the kit's style,
  budgets and checks.
- The part is flyable in the game: a new `electric` engine family, a `krypton`
  propellant with somewhere to store it, a plume.
- A project skill (`.claude/skills/`) describing the workflow, written from what
  actually happened in the trial.

## Non-goals

- Electrical power simulation (thrust limited by solar panels/batteries). Later
  project. The thruster's power draw is shown on the ship's sheet only, as the solar
  panel's output already is.
- Image-to-3D generation of the part.
- Gemini-made textures on the part (the kit's shared materials are used).
- Other new parts beyond what krypton storage needs.

## Anti-goals

- A part that looks like the concept but breaks kit rules (budgets, node layout,
  part_check failures, mounting flange sizes).
- A part that copies K2's actual hardware or branding.
- A skill written from imagination rather than from the trial's real steps.

## Constraints

- Gemini key: read only from `~/.config/gemini_key` via `gemini_image.py`; never
  printed or put on a command line.
- Branch (user decision): a new local branch `concept-thruster` from `main`. Only
  `gemini_image.py` is brought across from the evaluation branch, to
  `Utils/ConceptArt/gemini_image.py`; no other evaluation code. Nothing is pushed
  until the user says so.
- Kit rules: `Utils/PartKit` builders, `kitdefs.py` budgets (engine = hero:
  8 000–30 000 tris), Orbiter frame (stack axis +z, aft node at origin), shared
  materials (`mattex.py`), `part_check.py` must pass.
- Families need entries in `kitdefs.FAMILIES`, both `Parts/Stock/tech.json` profiles
  (`real`, `future`), and wherever the C++ editor lists propellants
  (`Src/Orbiter/Creator/ShapeEditUI.cpp`, `HangarSession.cpp` display names, tank
  part propellant choices). Tests in `Tests/Creator.Kit.cpp` cover families.
- Verification is local (no CI). Focused tests while working; full serial ctest at
  the end of the feature.
- Game checks run offscreen (Vulkan client, `ORBITER_VK_OFFSCREEN=1`).

## Approaches considered

- **A. Text concepts, build from the one picture.** Cheapest, most variety; one
  three-quarter view hides the back and the proportions, so the build guesses more.
- **B. Blockout first, Gemini paints variations over it.** Concepts fit the kit's
  sizes by construction, but the user picks surface treatments, not designs.
- **C. Concepts, then a turnaround of the pick (chosen by the user).** Round 1:
  about 6 concepts from text with a kit engine render as style reference. Round 2:
  the pick redrawn as front / side / back at kit proportions. Build from the
  turnaround. About 9–10 images (~$1.30).

## Design (as decided)

1. **Concept round.** About 6 Gemini images (gemini-3-pro-image), from a prompt
   describing a generic dual-channel Hall thruster for a large satellite bus, with a
   render of an existing kit engine as style reference. Published as a private
   gallery artifact with numbered options; the user replies with a number and
   optional notes ("3, with the nozzle of 5").
2. **Turnaround round.** The pick (plus notes) redrawn as an orthographic front,
   side and back sheet at the target proportions (mounting flange diameter from the
   kit's sizes). Shown to the user before the build; one redraw allowed if it drifts
   from the pick.
3. **Build.** A new PartKit builder written from the turnaround, in the style of
   the existing engine builders (docstring describing real hardware, shared
   materials, hero budget). Rendered beside the turnaround and the concept for a
   side-by-side look check by the user; the differences from the art are listed.
4. **Flyable.** `electric` family; `krypton` propellant; krypton storage; plume via
   the Vulkan client's existing `ion` plume type; power draw on the ship sheet.
   Flown offscreen on a test vessel: thrust, Isp and propellant use match the
   numbers.
5. **Skill.** Written after the build from the trial's real steps, prompts and
   pitfalls, using superpowers:writing-skills.

## Left to the builder

- The part name, sizes and how many size variants (one size is enough for the
  trial).
- Exact family numbers near the user's two versions (decided: one realistic, one
  strong). Realistic = the `real` tech profile: about 1 N at 20 kW, Isp around
  1 600–2 000 s, throttle about 0.02–1.0. Strong = the `future` profile: about
  200 N at about 3 000 s.
- Krypton density and where it is stored (likely a new choice on the existing
  `bottle` part as a high-pressure tank).
- Prompt wording, gallery layout, the exact look of the ion plume.

## Calls made after the builder check (Claude's, correctable)

- The plume type is set explicitly to `ion` on the part. The client's automatic pick
  draws `ion` only under 5 kN thrust (`OVP/VulkanClient/Plumes.cpp:124`) and turns
  exhaust under ~15 km/s (Isp ~1 530 s) into hydrolox.
- Krypton storage: a `krypton` choice on the existing `bottle` part (today it only
  offers `attitude`).
- The hard-coded propellant lists (`ShapeEditUI.cpp:172`, `HangarSession.cpp` names,
  tank choices) gain `krypton` where it makes sense; a shaped tank holding krypton is
  allowed.
- Power draw on the ship sheet the same way `solar` shows its output.

## User decisions after the builder check

- Two versions: realistic (Real profile) and strong (Future profile) of one part,
  as the other engines vary by tech profile.
- New branch from `main` with only the image script copied across (above).
