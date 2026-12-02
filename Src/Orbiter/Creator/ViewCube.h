// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// [layout19] Creator mode: the view cube (design 19, 6.1) - top right of
// the hangar's 3D view, a cube turned as the ship is seen, its faces
// labelled; a click on a face turns the camera to look at it (Front,
// Back, Left, Right, Top, Bottom); under it one-click Front, Side, Top,
// Bottom (a face may be turned away) and 3/4 (the hangar's 3/4 view).
// The labels follow the ship's axes in the camera's mode: in the ship's
// axes the nose (+z) is FRONT and +y TOP (a plane's); upright (a rocket
// on its tail) +z, the way up, is TOP and +y FRONT - so the face toward
// the viewer of a rocket on the pad never reads TOP.
// =======================================================================

#ifndef __CREATOR_VIEWCUBE_H
#define __CREATOR_VIEWCUBE_H

#include "Viewport.h"
#include "imgui.h"

namespace creator {
namespace viewcube {

	enum Face { FRONT, BACK, LEFT, RIGHT, TOP, BOTTOM, NFACE };
	/// The face's label ("FRONT" ...) and its outward axis in the ship's frame, in the camera's mode now
	const char *Label (Face f);
	Vector Axis (Face f);
	/// Draw the cube (top right of the hangar's view rectangle) and its 3/4 button
	void Draw (const View &v, ImDrawList *dl);
	/// A click at mp: on a face, the camera turns to look at it; on 3/4, the 3/4 view. True if it was the cube's
	bool Click (const ImVec2 &mp);
	/// The camera's angle [deg] from a face's axis (its direction from what it looks at to the eye)
	double AngleFrom (Face f);

} // namespace viewcube
} // namespace creator

#endif // !__CREATOR_VIEWCUBE_H
