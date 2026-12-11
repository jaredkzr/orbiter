// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// User input interface for graphics clients on non-Windows platforms.
//
// On Windows, Orbiter reads the keyboard and joystick via DirectInput and
// receives mouse events through the render window's message procedure.
// Elsewhere, the graphics client owns the render window and its event
// queue, and passes user input to Orbiter with these functions. They must
// be called from the simulation thread (e.g. from clbkUpdate).
// =======================================================================

#ifndef __ORBITERINPUT_H
#define __ORBITERINPUT_H

#include "OrbiterAPI.h"

#ifndef _WIN32

/**
 * \brief Report a key press or release.
 * \param key key code (OAPI_KEY_xxx)
 * \param down true if the key was pressed, false if released
 */
OAPIFUNC void oapiInputKey (DWORD key, bool down);

/**
 * \brief Report a mouse button event.
 * \param event WM_LBUTTONDOWN, WM_LBUTTONUP, WM_RBUTTONDOWN or WM_RBUTTONUP
 * \param x, y mouse position in the render window [pixel]
 */
OAPIFUNC void oapiInputMouseButton (UINT event, int x, int y);

/**
 * \brief Report mouse motion.
 * \param x, y new mouse position in the render window [pixel]
 * \param dx, dy relative motion [pixel]. This is also reported while the
 *   cursor is captured (camera rotation mode), when x and y are fixed.
 */
OAPIFUNC void oapiInputMouseMove (int x, int y, int dx, int dy);

/**
 * \brief Report mouse wheel rotation.
 * \param delta rotation in Windows units (120 per notch, positive away from the user)
 * \param x, y mouse position in the render window [pixel]
 */
OAPIFUNC void oapiInputMouseWheel (int delta, int x, int y);

/**
 * \brief Report a change of the render window's input focus.
 */
OAPIFUNC void oapiInputFocus (bool active);

/**
 * \brief Request the end of the simulation session (e.g. the render window was closed).
 */
OAPIFUNC void oapiInputCloseRequest ();

/**
 * \brief Returns true while Orbiter wants the mouse captured, i.e. the
 *   cursor hidden and relative motion reported (camera rotation mode).
 */
OAPIFUNC bool oapiInputMouseCaptured ();

/// Game controller buttons (OAPI_CONTROLLERSTATE::buttons of a gamepad)
enum {
	OAPI_PAD_A, OAPI_PAD_B, OAPI_PAD_X, OAPI_PAD_Y,
	OAPI_PAD_BACK, OAPI_PAD_GUIDE, OAPI_PAD_START,
	OAPI_PAD_LSTICK, OAPI_PAD_RSTICK, OAPI_PAD_LSHOULDER, OAPI_PAD_RSHOULDER,
	OAPI_PAD_DPAD_UP, OAPI_PAD_DPAD_DOWN, OAPI_PAD_DPAD_LEFT, OAPI_PAD_DPAD_RIGHT,
	OAPI_PAD_NBUTTON
};

/// Gamepad axes (OAPI_CONTROLLERSTATE::axis of a gamepad)
enum {
	OAPI_PAD_LEFTX, OAPI_PAD_LEFTY, OAPI_PAD_RIGHTX, OAPI_PAD_RIGHTY,
	OAPI_PAD_LTRIGGER, OAPI_PAD_RTRIGGER
};

/// State of a game controller
struct OAPI_CONTROLLERSTATE {
	/// A gamepad (standard layout: axes and buttons OAPI_PAD_xxx), or a
	/// joystick (axes X, Y, Z, Rx, Ry, Rz, slider 0, slider 1 and numbered buttons)
	bool gamepad;
	/// Axis positions, -1 to 1 (gamepad triggers 0 to 1; stick Y axes
	/// positive towards the user)
	float axis[8];
	int naxis;
	/// Button states, one bit per button
	unsigned int buttons[4];
	/// Hat switch: -1 centred, else the direction in hundredths of a
	/// degree clockwise from forward
	int hat;
};

/**
 * \brief Report the connected game controllers (on startup and whenever
 *   one is added or removed). Their order defines the joystick device
 *   index of the configuration (index i is device i+1).
 * \param n number of controllers
 * \param names product names
 */
OAPIFUNC void oapiInputControllers (int n, const char *const *names);

/**
 * \brief Report the state of a game controller (once per frame).
 * \param idx controller index (see oapiInputControllers)
 */
OAPIFUNC void oapiInputControllerState (int idx, const OAPI_CONTROLLERSTATE *state);

/**
 * \brief Screen position of a named interactive element (e.g. "map.node0",
 *   "replay.live"), published by the user interface while it is drawn;
 *   for input tests.
 * \param name element name
 * \param x, y position [pixels]
 * \return false if the element was not drawn in the last frame
 */
OAPIFUNC bool oapiInputUiAnchor (const char *name, float *x, float *y);

/**
 * \brief [camera19] A probe of the creator's hangar, for input tests (Lua: creator.<name> ()):
 *   "ship_in_view" (1: the ship is in the 3D view; value in: the least fraction of the view it
 *   must fill, 0: 0.15), "eye_outside_hull" (1: the camera is not inside the ship's hull),
 *   "pivot_on_ship" (1: what the camera looks at is on the ship), "pivot_at_selection" (1: it
 *   orbits the selection's centre, else the ship's), "ship_framed", "selection_framed" (1: all of
 *   it in the view, at least 30 % of it), "part_count" (the definition's parts); [layout19]
 *   "view_fraction" (the share of the screen's width across its middle not covered by a window),
 *   "camera_polar_deg" (the camera's angle from the view cube's TOP face), "guide_height" (the guide
 *   strip's height at 1080 lines, 0 none), "camera_angle_deg:<FACE>" (from a cube face's axis),
 *   "cube_axis:<FACE>" (its ship axis: 1 x, 2 y, 3 z, negative the minus side), "camera_phi_deg",
 *   "camera_tht_deg" (the camera's azimuth and polar), "view_width_fraction" (the view rectangle's
 *   width over the screen's), "slim_overlap" (the slim bar's figures over its controls [px]),
 *   "display_w", "display_h" (the screen's size [px]); [r19] "placing:markers", "placing:fitting",
 *   "placing:mode" (0 none, 1 root, 2 node, 3 surface, 4 free), "placing:fallback", "placing:ghost", "placing:ghostparts";
 *   [gizmo19] "part_pos:<id>:x|y|z" (a part's position, design frame [m]), "hidden_count", "xray", "selected_count",
 *   "ship_axis:<a>:<c>" (the ship's axis a, component c, in its surface body's frame); [B1] "ship_def" (the live
 *   ship made from its definition), "ship_mesh_count"; [panes19] "shape_panes" (Shape mode's flat panes drawn in
 *   the last frame, 0 none), "pane_ppm:side|top|front|section" (a pane's pixels per metre), "pane_context:<pane>"
 *   (the rest of the ship as the pane draws it: width + height [m]; section: the parts cut there), "section_shared";
 *   [shapeops19] "camera_kept" (Shape mode's Assemble camera kept), "shape_points" (the shaped part's points a section,
 *   0 superellipses), "part_volume:<id>" (a shaped part's volume [m3]), "pane_dragging" (a drag in a pane),
 *   "shape_points_shown" (the points a section Shape mode shows), "shape_selected" (its picked points), "def_hash"
 *   (the definition as written, hashed); [4.3] "part_param:<id>:<json pointer>" (a shaped part's parameter); [refimg19]
 *   "ref_mpp:<view>" (a reference image's metres a pixel, 0 none), "ship_file:<path>" (a file in the ship's folder).
 * \param name the probe
 * \param value in: the probe's argument (0 none); out: its value
 * \return false if there is no such probe or no hangar
 */
OAPIFUNC bool oapiCreatorProbe (const char *name, double *value);
/// [r19] A text probe of the hangar ("placing:text": what the part in hand's candidate says; "" none;
/// [gizmo19] "selected": the selected part (Build) or element (Systems); [refimg19] "ref_file:<view>": a reference
/// image's file, as the definition has it);
/// false if there is no such probe
OAPIFUNC bool oapiCreatorProbeText (const char *name, char *buf, int len);

/**
 * \brief The user interface's elements drawn in the last frame (as
 *   oapiInputUiAnchor), for remote control: one per line, "name x y".
 * \param prefix only names starting with this (empty: all)
 * \param buf, len the text (truncated to len)
 * \return the length of the full text
 */
OAPIFUNC int oapiInputUiAnchorList (const char *prefix, char *buf, int len);

/**
 * \brief The user interface's widgets visible in the last frame (labels and
 *   places; see UiAnchor.h's Widgets), one per line:
 *   "x y w h<TAB>window<TAB>label<TAB>state". oapiInputUiAnchor finds one
 *   as "ui:<label>".
 * \param filter only those whose label or window contains it (empty: all)
 * \param buf, len the text (truncated to len)
 * \return the length of the full text
 */
OAPIFUNC int oapiInputUiWidgetList (const char *filter, char *buf, int len);

#endif // !_WIN32

#endif // !__ORBITERINPUT_H
