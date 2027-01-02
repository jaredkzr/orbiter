// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// The warp field's lens the graphics client draws this frame (WarpLens.h),
// and where the markers of what lies behind it belong: on the picture of
// it, not where it would be without the field.
// =======================================================================

#ifndef __WARPVIEW_H
#define __WARPVIEW_H

#include "OrbiterAPI.h"

namespace warpview {
	/// The client's lens from now on (null: none)
	void Set (const WARPLENS *lens);
	/// Where something at dir (global, from the camera; unit), dist [m] away, is seen: dir is changed to that.
	/// false: its light does not come in. dir is then where a marker stands for it: in the
	/// dark part of the sky, in the order the directions have without the field
	bool Seen (VECTOR3 &dir, double dist);
}

#endif // !__WARPVIEW_H
