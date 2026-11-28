// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// Creator mode: the kit catalogue in the hangar (KitSession.cpp; design 5, M2b)

#ifndef __CREATOR_KITSESSION_H
#define __CREATOR_KITSESSION_H

#include "imgui.h"

namespace creator {
namespace kit {
	class Catalogue;
	/// The installed kits (Parts/ in the Orbiter folder), read once
	const Catalogue &Installed ();
	/// Before Save: the kit's values copied into the ship being edited (an undo step). False: no kit part
	bool BeforeSave ();
	/// A ship was opened: a newer kit's values are offered when its parts were made with an older one
	void Opened ();
	/// The offer (the hangar's panels; nothing when there is none)
	void DrawOffer (const ImVec2 &displaySize);
}
}

#endif // !__CREATOR_KITSESSION_H
