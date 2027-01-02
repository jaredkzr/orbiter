// Copyright (c) Martin Schweiger
// Licensed under the MIT License

#include "WarpView.h"
#include "WarpLens.h"
#include <memory>

namespace {
	WARPLENS cur{};
	warplens::gl::WlView view;
	std::unique_ptr<warplens::OpenSky> open;
	std::unique_ptr<warplens::SeatSky> seat; // (made at the first marker of a frame)
}

void warpview::Set (const WARPLENS *lens)
{
	const bool same = lens && cur.shown && cur.seat == lens->seat && cur.speed == lens->speed;
	if (!same || !lens->seat) seat.reset ();
	open.reset ();
	if (!lens) { cur.shown = false; return; }
	cur = *lens;
	view = warplens::View (cur.speed, warplens::gl::vec3 (cur.camera.x, cur.camera.y, cur.camera.z), cur.seat);
}

bool warpview::Seen (VECTOR3 &dir, double dist)
{
	if (!cur.shown || dist < cur.nearest) return true;
	double x = dotp (dir, cur.axis[0]), y = dotp (dir, cur.axis[1]), z = dotp (dir, cur.axis[2]);
	bool in;
	if (cur.seat) {
		if (!seat) seat = std::make_unique<warplens::SeatSky> (view);
		in = seat->Seen (x, y, z);
	} else {
		if (!open) open = std::make_unique<warplens::OpenSky> (view);
		in = open->Seen (x, y, z);
	}
	dir = cur.axis[0] * x + cur.axis[1] * y + cur.axis[2] * z;
	return in;
}
