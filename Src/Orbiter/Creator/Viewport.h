// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// =======================================================================
// Creator mode: drawing in the hangar's 3D view with ImGui - points of the
// ship (its vessel frame, origin at the CG) projected through the camera
// onto the screen, and the marks the editor draws there (arrows, rings,
// the CG symbol, labels).
// =======================================================================

#ifndef __CREATOR_VIEWPORT_H
#define __CREATOR_VIEWPORT_H

#include "Vecmat.h"
#include "imgui.h"

class Vessel;

namespace creator {

	/// The camera and the ship's frame for one frame
	struct View {
		/// Take the camera and the vessel's state; false if there is no camera
		bool Begin (const Vessel *v);
		/// A point of the vessel frame on the screen; false if behind the camera
		bool Project (const Vector &local, ImVec2 &s) const;
		/// Screen pixels per metre at a point of the vessel frame
		float Scale (const Vector &local) const;
		/// A point of the vessel frame in the camera frame (z: forward)
		Vector ToCamera (const Vector &local) const;
		/// The direction from the camera into the scene under a screen point (vessel frame)
		Vector Ray (const ImVec2 &s) const;
		/// The camera's position in the vessel frame
		Vector Eye () const;

		Vector cpos, vpos;   // camera, vessel (global)
		Matrix crot, vrot;   // camera, vessel frame -> global
		double f = 1.0;      // pixels per unit of tan
		ImVec2 c;            // the screen's centre
	};

	// ---- marks (draw lists in screen pixels; 3D ones clipped at the camera) ----

	void Line (const View &v, ImDrawList *dl, const Vector &a, const Vector &b, ImU32 col, float th);
	/// An arrow from a to b (vessel frame), its head size [pixels]
	void Arrow (const View &v, ImDrawList *dl, const Vector &a, const Vector &b, ImU32 col, float th, float head);
	/// A circle of radius r about c, perpendicular to n (vessel frame)
	void Ring (const View &v, ImDrawList *dl, const Vector &c, const Vector &n, double r, ImU32 col, float th, int seg = 32);
	/// The centre of gravity's symbol (a circle in quarters)
	void CgSymbol (ImDrawList *dl, const ImVec2 &p, float r);
	/// A small label with a dark outline, left edge at p (centred vertically)
	void Label (ImDrawList *dl, const ImVec2 &p, ImU32 col, const char *text);
	/// A diamond (touchdown points)
	void Diamond (ImDrawList *dl, const ImVec2 &p, float r, ImU32 fill, ImU32 edge);

	/// Axis colours of the move handles (x, y, z)
	ImU32 AxisColour (int axis, float alpha = 1.0f);

} // namespace creator

#endif // !__CREATOR_VIEWPORT_H
