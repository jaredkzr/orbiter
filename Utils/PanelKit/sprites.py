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
    # dial: cell = the full diameter
    add("dial_bezel", 64, 64)
    add("dial_face", 64, 64)
    add("dial_needle", 64, 64, rotates=True)
    add("dial_needle_shadow", 64, 64, rotates=True)
    add("dial_hub", 16, 16)
    add("dial_glass", 64, 64)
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
    # switches: one cell, the nut's centre at its centre
    for n in ["switch_nut", "switch_bat_up", "switch_bat_centre", "switch_bat_down", "guard_closed", "guard_open"]:
        add(n, 32, 64)
    # buttons
    for st in BUTTON_STYLES:
        for state in ["off", "lit", "pressed"]:
            add("button_%s_%s" % (st, state), 32, 32, content=(6, 10, 20, 12))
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
