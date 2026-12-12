// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [basebuilder] The base-kit piece catalogue (Src/Orbiter/BaseKit.h): the
// pieces, their body variants, their lights placed in a base and their
// footprints.

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "BaseKit.h"
#include "BaseText.h"
#include <cmath>
#include <fstream>
#include <sstream>

using Catch::Approx;

TEST_CASE ("Catalogue lists the kit", "[LoadsKit]")
{
	basekit::Catalogue c;
	std::string err;
	REQUIRE (c.Load (KIT_CFG, &err));
	const basekit::Piece *o = c.Find ("OFFICE");
	REQUIRE (o);
	CHECK (o->mesh == "office");
	CHECK (o->category == "earth");
	CHECK (o->hasBox);
	CHECK (o->name == "Office");
	REQUIRE (c.Find ("space_hab_moon"));
	CHECK (c.Find ("space_hab_moon")->group == "hab");
	CHECK (c.Find ("space_hab_moon")->variant == "moon");
	REQUIRE (c.Find ("MLP"));
	CHECK (c.Find ("MLP")->category == "hidden");
	CHECK (c.Find ("Brighton_ground") == nullptr);
	CHECK (c.Pieces ().size () >= 55);
}

TEST_CASE ("Variants by body, then surface class, then moon", "[Variants]")
{
	basekit::Catalogue c;
	REQUIRE (c.Load (KIT_CFG));
	CHECK (c.Resolve ("hab", "Mars", "") == "space_hab_mars");
	CHECK (c.Resolve ("hab", "Mars", "Ice") == "space_hab_mars"); // (the name wins)
	CHECK (c.Resolve ("isru", "Ganymede", "") == "space_isru_callisto");
	CHECK (c.Resolve ("padberm", "TRAPPIST-1f", "Ice") == "space_padberm_europa");
	CHECK (c.Resolve ("hab", "Nowhere", "Desert") == "space_hab_mars");
	CHECK (c.Resolve ("hab", "Nowhere", "") == "space_hab_moon");
	CHECK (c.Resolve ("nosuch", "Mars", "") == "");
}

TEST_CASE ("A malformed catalogue is refused with its line", "[MalformedRefused]")
{
	basekit::Catalogue c;
	std::string err;
	CHECK_FALSE (c.Parse ("PIECE office\n  BOX 1 2\nEND\n", &err));
	CHECK (err.find ("line 2") != std::string::npos);
	CHECK (c.Pieces ().empty ());
	CHECK_FALSE (c.Parse ("PIECE office\n  NAME Office\n", &err)); // (no END)
	CHECK_FALSE (c.Parse ("PIECE office\n  COLOUR red\nEND\n", &err)); // (unknown keyword)
	CHECK (c.Pieces ().empty ());
}
