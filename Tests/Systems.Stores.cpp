// Systems engine: stores.
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "Stores.h"

using namespace osys;
using Catch::Approx;

static Stores Make()
{
	Stores s;
	s.Init({ {"o2", "o2", 120, 0.5}, {"h2", "h2", 15, 1.0} });
	return s;
}

TEST_CASE("initial fill", "[systems][stores]")
{
	Stores s = Make();
	CHECK(s.Count() == 2);
	CHECK(s.Mass(s.Find("o2")) == Approx(60));
	CHECK(s.Capacity(s.Find("o2")) == 120);
	CHECK(s.Id(1) == "h2");
}

TEST_CASE("draw clamps at empty", "[systems][stores]")
{
	Stores s = Make();
	int i = s.Find("o2");
	s.SetMass(i, 1);
	CHECK(s.Draw(i, 3) == Approx(1));
	CHECK(s.Mass(i) == 0);
	CHECK(s.Draw(i, 1) == 0);
}

TEST_CASE("add clamps at capacity", "[systems][stores]")
{
	Stores s = Make();
	int i = s.Find("h2");
	CHECK(s.Add(i, 5) == 0);
	s.SetMass(i, 14);
	CHECK(s.Add(i, 5) == Approx(1));
	CHECK(s.Mass(i) == Approx(15));
}

TEST_CASE("negative requests do nothing", "[systems][stores]")
{
	Stores s = Make();
	int i = s.Find("o2");
	CHECK(s.Draw(i, -1) == 0);
	CHECK(s.Add(i, -1) == 0);
	CHECK(s.Mass(i) == Approx(60));
}

TEST_CASE("set mass clamps to range", "[systems][stores]")
{
	Stores s = Make();
	int i = s.Find("o2");
	s.SetMass(i, 500); CHECK(s.Mass(i) == 120);
	s.SetMass(i, -5);  CHECK(s.Mass(i) == 0);
}

TEST_CASE("total mass sums all stores", "[systems][stores]")
{
	CHECK(Make().TotalMass() == Approx(75));
}

TEST_CASE("Find unknown returns -1", "[systems][stores]")
{
	Stores s = Make();
	CHECK(s.Find("nope") == -1);
	CHECK(s.Draw(-1, 1) == 0); // a bad index is harmless
	CHECK(s.Mass(-1) == 0);
}
