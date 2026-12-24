// Systems engine: the JSON description loader.
#include <catch2/catch_test_macros.hpp>
#include "Description.h"

using namespace osys;

static std::string Fixture(const char* name) { return std::string(SYSTEMS_FIXTURES) + "/" + name; }

static bool Fails(const std::string& json, std::string& err)
{
	Description d;
	bool ok = true;
	REQUIRE_NOTHROW(ok = LoadDescription(json, d, err));
	return !ok;
}

TEST_CASE("minimal file loads", "[systems][description]")
{
	Description d; std::string err;
	REQUIRE(LoadDescriptionFile(Fixture("minimal.json"), d, err));
	CHECK(err.empty());
	CHECK(d.controls.empty());
	CHECK(d.stores.empty());
	CHECK(d.sources.empty());
	CHECK(d.loads.empty());
	CHECK(d.nodes.empty());
	CHECK(d.volumes.empty());
	CHECK(d.presets.empty());
}

TEST_CASE("full fixture loads", "[systems][description]")
{
	Description d; std::string err;
	REQUIRE(LoadDescriptionFile(Fixture("full.json"), d, err));
	CHECK(d.sources.size() == 4);
	CHECK(d.sources[1].type == SourceType::FuelCell);
	CHECK(d.sources[3].type == SourceType::Apu);
	CHECK(d.volumes[0].volume == 24);
	CHECK(d.presets.at("running").at("bat_a") == 1);
	CHECK(d.nodes[1].maxTemp == 330);
	CHECK(d.nodes[0].maxTemp == 0);
	CHECK(d.crew.count == 2);
	CHECK(d.links[1].b == "outside");
}

TEST_CASE("unknown reference is named", "[systems][description]")
{
	std::string err;
	CHECK(Fails(R"({"format":1,"electrical":{"loads":[{"id":"x","bus":"nope","power":5}]}})", err));
	CHECK(err.find("loads[0]") != std::string::npos);
	CHECK(err.find("bus") != std::string::npos);
	CHECK(err.find("nope") != std::string::npos);
}

TEST_CASE("missing required key is named", "[systems][description]")
{
	std::string err;
	CHECK(Fails(R"({"format":1,"stores":[{"id":"o2","kind":"o2"}]})", err));
	CHECK(err.find("stores[0]") != std::string::npos);
	CHECK(err.find("capacity") != std::string::npos);
}

TEST_CASE("wrong type is reported not thrown", "[systems][description]")
{
	std::string err;
	CHECK(Fails(R"({"format":1,"stores":[{"id":"o2","kind":"o2","capacity":"big"}]})", err));
	CHECK(err.find("capacity") != std::string::npos);
}

TEST_CASE("bad format and bad JSON", "[systems][description]")
{
	std::string err;
	CHECK(Fails(R"({"format":2})", err));
	CHECK_FALSE(err.empty());
	err.clear();
	CHECK(Fails("{not json", err));
	CHECK_FALSE(err.empty());
}

TEST_CASE("duplicate ids rejected", "[systems][description]")
{
	std::string err;
	CHECK(Fails(R"({"format":1,"electrical":{"buses":[{"id":"main_a"},{"id":"main_a"}]}})", err));
	CHECK(err.find("main_a") != std::string::npos);
}

TEST_CASE("outside is only valid as a link end", "[systems][description]")
{
	std::string err;
	CHECK(Fails(R"({"format":1,"cabin":{"crew":{"volume":"outside","count":1}}})", err));
	CHECK(err.find("outside") != std::string::npos);
}

TEST_CASE("impossible numbers are rejected with the key named", "[systems][description][review]")
{
	struct Case { const char* json; const char* key; };
	const Case cases[] = {
		{R"({"format":1,"thermal":{"nodes":[{"id":"c","capacity":1}]},"cabin":{"volumes":[{"id":"v","node":"c","volume":0}]}})", "volume"},
		{R"({"format":1,"thermal":{"nodes":[{"id":"c","capacity":-5}]}})", "capacity"},
		{R"({"format":1,"thermal":{"nodes":[{"id":"c","capacity":1}]},"cabin":{"volumes":[{"id":"v","node":"c","volume":1}],"crew":{"volume":"v","count":-2}}})", "count"},
		{R"({"format":1,"thermal":{"nodes":[{"id":"c","capacity":1}]},"cabin":{"volumes":[{"id":"v","node":"c","volume":1}],"crew":{"volume":"v","count":1.5}}})", "count"},
		{R"({"format":1,"electrical":{"buses":[{"id":"m"}],"loads":[{"id":"l","bus":"m","power":-1}]}})", "power"},
		{R"({"format":1,"electrical":{"buses":[{"id":"m"}],"sources":[{"id":"s","type":"solar","bus":"m","area":1,"efficiency":0}]}})", "efficiency"},
		{R"({"format":1,"electrical":{"buses":[{"id":"m"}],"sources":[{"id":"s","type":"fuelcell","bus":"m","maxPower":1,"o2PerJ":-1,"h2PerJ":1}]}})", "o2PerJ"},
		{R"({"format":1,"controls":[{"id":"x","positions":1e12}]})", "positions"},
		{R"({"format":1,"stores":[{"id":"o2","capacity":-1}]})", "capacity"},
	};
	for (const auto& c : cases) {
		INFO(c.json);
		std::string err;
		CHECK(Fails(c.json, err));
		CHECK(err.find(c.key) != std::string::npos);
	}
}

TEST_CASE("a section of the wrong type is an error", "[systems][description][review]")
{
	for (const char* j : {R"({"format":1,"thermal":5})", R"({"format":1,"electrical":[1,2]})",
	                      R"({"format":1,"cabin":"x"})", R"({"format":1,"presets":[]})"}) {
		INFO(j);
		std::string err;
		CHECK(Fails(j, err));
		CHECK_FALSE(err.empty());
	}
}
