# Concept art

Gemini draws options for a new asset; the user picks one; the asset is then built
procedurally (PartKit, BaseKit, ...) with the picked art as its reference. The art is
never the geometry.

| File | Does |
|---|---|
| `gemini_image.py` | one image from a prompt (and optional reference images); the key is read from `$GEMINI_KEY_FILE` (default `~/.config/gemini_key`), never from the command line |
| `concepts.py` | `round`: one image per design direction of a brief (`NN.png`, `round.json`; resumable, failures recorded); `gallery`: a numbered page to pick from; `turnaround`: the pick redrawn as front / side / back |
| `test_concepts.py` | `python3 -m unittest Utils/ConceptArt/test_concepts.py -v` (no network) |

A brief (`brief.json`): `{"subject": "...", "style": "...", "variants": ["direction 1", ...]}`.
Work goes to `out/concept/<name>/` (not committed). Pass a render of a kit part as
`--style` so the concepts look like they belong in the kit. About 15 s and $0.13 an image
(gemini-3-pro-image).
