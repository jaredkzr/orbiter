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
