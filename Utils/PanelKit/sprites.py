# Copyright (c) the Orbiter fork contributors
# Licensed under the MIT License

"""The classic panel style's sprite list (out/vessel-format/impl9-panels/ART-SPEC.md,
section 3): every sprite's name, cell size in mm, and its pivot, 9-slice margins
and content rectangle (in mm). The placeholder script and the atlas check share it;
the real builders must make exactly these.
"""

COLOURS = ["green", "amber", "white", "red", "blue"]
LAMP_COLOURS = ["amber", "red", "green", "white", "blue"]
BUTTON_STYLES = ["grey", "red", "green", "amber", "blue"]
GLYPHS = [str(d) for d in range(10)] + ["minus", "dp", "ghost"]

# [relight] ART-SPEC v2 (out/vessel-format/impl9-panels/ART-SPEC-v2.md): the wear variants' counts
# (variant 0 is the plain name, the others <name>~1 ...) and the sprites a set may leave out
VARIANTS = {"plate_screw": 4, "dial_flange": 3, "dial_bezel": 3, "adi_case": 2, "mfd_bezel": 2, "switch_nut": 3,
            "knob_skirt": 2, "guard_closed": 2, "guard_open": 2, "lamp_off": 2, "tape_bezel": 2, "bar_slot": 2,
            "readout_window": 2, "lever_slot": 2, "warn_frame": 2}
for _st in ["grey", "red", "green", "amber", "blue"]:
    for _state in ["off", "lit", "pressed"]:
        VARIANTS["button_%s_%s" % (_st, _state)] = 2
for _c in ["amber", "red", "green", "white", "blue"]:
    VARIANTS["lamp_%s_on" % _c] = 2
# [subpanel] round 3: the plate's fasteners and tone overlays have variants too
VARIANTS.update({"subpanel": 2, "plate_fastener": 4, "subpanel_tone": 4})
OPTIONAL = {"dial_flange", "subpanel", "plate_fastener", "subpanel_tone", "lamp_glass", "button_glass"}
# the sprites whose emission mask may glow (lit lenses, lit legend windows, lit segments)
def emissive(name):
    return (name.startswith("lamp_") and name.endswith("_on")) or (name.startswith("button_") and name.endswith("_lit")) \
        or (name.startswith("seg_") and not name.endswith("_ghost"))


def sprites():
    """name -> dict(mm=(w, h), pivot=bool, slice=mm or None, content=(x, y, w, h) mm or None,
    rotates=bool, tile=bool)"""
    s = {}

    def add(name, w, h, rotates=False, slice_=None, content=None, tile=False):
        s[name] = dict(mm=(w, h), rotates=rotates, slice=slice_, content=content, tile=tile)

    # plate
    add("plate_grey", 64, 64, tile=True)
    add("plate_edge", 16, 16, slice_=4)
    add("plate_screw", 8, 8)
    # [subpanel] (optional) a plate let into the main one under a frame widget: its edge with a quarter-turn fastener in
    # each fixed corner; more fasteners along its edges; a faint tone over its face (each variant another tone)
    add("subpanel", 16, 16, slice_=7)
    add("plate_fastener", 8, 8)
    add("subpanel_tone", 8, 8)
    # dial: cell = the full diameter
    add("dial_bezel", 64, 64)
    add("dial_face", 64, 64)
    add("dial_needle", 64, 64, rotates=True)
    add("dial_needle_shadow", 64, 64, rotates=True)
    add("dial_hub", 16, 16)
    add("dial_glass", 64, 64)
    add("dial_flange", 64, 64)  # [relight] (optional: the mounting flange over the dial's square)
    # tape and bar
    add("tape_bezel", 20, 40, slice_=3)
    add("tape_glass", 20, 40, slice_=3)
    add("tape_pointer", 8, 6)
    add("bar_slot", 12, 40, slice_=2.5)
    add("bar_glass", 12, 40, slice_=2.5)
    # readout
    add("readout_window", 32, 12, slice_=2.5, content=(2.5, 2.5, 27, 7))
    add("readout_glass", 32, 12, slice_=2.5)
    for c in COLOURS:
        for g in GLYPHS:
            add("seg_%s_%s" % (c, g), 6, 10)
    # lamps
    add("lamp_off", 24, 9, slice_=2, content=(2, 1.5, 20, 6))
    for c in LAMP_COLOURS:
        add("lamp_%s_on" % c, 24, 9, slice_=2, content=(2, 1.5, 20, 6))
    add("warn_frame", 16, 16, slice_=3)
    add("lamp_glass", 24, 9, slice_=2)  # [subpanel] (optional: the lens's clear glass, drawn over the legend)
    # switches: one cell, the nut's centre at its centre
    for n in ["switch_nut", "switch_bat_up", "switch_bat_centre", "switch_bat_down", "guard_closed", "guard_open"]:
        add(n, 32, 64)
    # buttons
    for st in BUTTON_STYLES:
        for state in ["off", "lit", "pressed"]:
            add("button_%s_%s" % (st, state), 32, 32, content=(6, 10, 20, 12))
    add("button_glass", 32, 32)  # [subpanel] (optional: the legend window's clear glass, drawn over the legend)
    # knob
    add("knob_skirt", 32, 32)
    add("knob_cap", 32, 32, rotates=True)
    add("knob_cap_shadow", 32, 32, rotates=True)
    # lever
    add("lever_slot", 12, 48, slice_=4)
    add("lever_handle", 32, 12)
    # MFD
    add("mfd_bezel", 150, 138)
    add("mfd_button", 16, 10)
    add("mfd_button_pressed", 16, 10)
    # ADI
    for n in ["adi_case", "adi_shade", "adi_glass", "adi_symbol"]:
        add(n, 128, 128)
    add("adi_bank_pointer", 128, 128, rotates=True)
    add("adi_bank_pointer_shadow", 128, 128, rotates=True)
    return s
