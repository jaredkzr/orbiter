// Vessel definitions: the engine look and sound keys (Src/Orbiter/VesselDefFx),
// parsed, validated and written without Orbiter. Doc/VesselDef.md "Engine
// look and sound".

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "VesselDef.h"
#include "VesselDefFx.h"

using namespace vdef;
using Catch::Matchers::WithinAbs;

static const char *DEF = R"({
  "format": 1, "class": "FxKestrel",
  "parts": [ {"id": "core", "mass": 500, "inertia": [2, 2, 1]} ],
  "tanks": [ {"id": "main", "capacity": 750} ],
  "thrusters": [
    {"id": "main", "pos": [0, 0, -4], "dir": [0, 0, 1], "thrust": 3e5, "isp": 3300, "tank": "main",
     "exhausts": [ {"length": 8, "width": 1}, {"length": 8, "width": 1, "plume": {"length": 2, "smoke": "none"}} ],
     "plume": {"type": "kerolox", "scale": 1.2, "brightness": 0.8,
               "smoke": {"colour": [0.6, 0.5, 0.4], "opacity": 0.4, "life": 10, "trail": 0.5}},
     "sound": {"level": 1.5, "pitch": 0.8, "file": "engine.wav"},
     "light": {"range": 300, "colour": [1, 0.7, 0.4], "intensity": 1.5, "pos": [0, 0, -12]},
     "gimbal": {"range": 6, "rate": 20, "anim": {"pitch": "gimbal", "yaw": "gimbalYaw"}}},
    {"id": "rcs", "pos": [0, 0, 3], "dir": [0, 1, 0], "thrust": 100, "isp": 3000, "tank": "main",
     "plume": "auto", "sound": "auto", "light": "none"}
  ],
  "groups": {"main": ["main"], "rcs": {"pitchup": ["rcs"]}},
  "animations": [ {"id": "gimbal"}, {"id": "gimbalYaw"}, {"id": "gear"} ],
  "sound": {"engine_level": 1.2, "rumble": 1.5, "voice": "XRSound-FxKestrel.cfg"}
})";

static bool Has (const std::vector<Finding> &f, Finding::Level lvl, const std::string &path)
{
	for (const auto &x : f) if (x.level == lvl && x.path == path) return true;
	return false;
}

TEST_CASE("Engine look and sound keys parse", "[VesselDefFx]")
{
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(DEF, d, f));
	Validate(d, f);
	for (const auto &x : f) INFO(ToString(x));
	CHECK_FALSE(HasErrors(f));
	CHECK_FALSE(Has(f, Finding::INFO, "sound"));   // (no longer "reserved for a later stage")
	CHECK_FALSE(Has(f, Finding::WARNING, "thrusters/main/gimbal/anim"));

	fx::ThrusterFx m = fx::ParseThruster(d.thrusters[0]);
	CHECK(m.plume.given);
	CHECK(m.plume.type == "kerolox");
	CHECK_THAT(*m.plume.scale, WithinAbs(1.2, 1e-12));
	CHECK_FALSE(m.plume.length);
	CHECK_THAT(*m.plume.brightness, WithinAbs(0.8, 1e-12));
	REQUIRE(m.plume.smoke);
	CHECK(m.plume.smoke->mode == "spec");
	CHECK_THAT((*m.plume.smoke->colour)[2], WithinAbs(0.4, 1e-12));
	CHECK_THAT(*m.plume.smoke->trail, WithinAbs(0.5, 1e-12));
	REQUIRE(m.exhaustPlumes.size() == 2);
	CHECK_FALSE(m.exhaustPlumes[0].given);
	CHECK(m.exhaustPlumes[1].given);
	CHECK_THAT(*m.exhaustPlumes[1].length, WithinAbs(2.0, 1e-12));
	CHECK(m.exhaustPlumes[1].smoke->mode == "none");
	CHECK(m.sound.given);
	CHECK_THAT(m.sound.level, WithinAbs(1.5, 1e-12));
	CHECK(m.sound.file == "engine.wav");
	CHECK(m.light.mode == "spec");
	CHECK_THAT(m.light.range, WithinAbs(300, 1e-12));
	CHECK_THAT(m.light.attenuation[2], WithinAbs(2e-3, 1e-15)); // (the default)
	CHECK(m.gimbal.given);
	CHECK_THAT(m.gimbal.range, WithinAbs(6, 1e-12));
	CHECK(m.gimbal.animPitch == "gimbal");
	CHECK(m.gimbal.animYaw == "gimbalYaw");
	CHECK(fx::GimbalJson(m.gimbal)["anim"] == json({{"pitch", "gimbal"}, {"yaw", "gimbalYaw"}}));

	fx::ThrusterFx r = fx::ParseThruster(d.thrusters[1]);
	CHECK_FALSE(r.plume.given);
	CHECK_FALSE(r.sound.given);
	CHECK(r.light.mode == "none");
	CHECK_FALSE(r.gimbal.given);

	fx::VesselSound s = fx::ParseSound(d);
	CHECK(s.given);
	REQUIRE(s.tune.size() == 2);
	CHECK(s.tune[0].first == "engine_level");
	CHECK(s.voice == "XRSound-FxKestrel.cfg");
}

TEST_CASE("Engine look and sound keys survive a canonical write", "[VesselDefFx]")
{
	VesselDef d, d2;
	std::vector<Finding> f;
	REQUIRE(Parse(DEF, d, f));
	std::string text = Write(d);
	REQUIRE(Parse(text, d2, f));
	CHECK(Write(d2) == text);
	CHECK(fx::PlumeJson(fx::ParseThruster(d2.thrusters[0]).plume) == fx::PlumeJson(fx::ParseThruster(d.thrusters[0]).plume));
	CHECK(fx::VesselSoundJson(fx::ParseSound(d2)) == fx::VesselSoundJson(fx::ParseSound(d)));
	// (the writers: "auto" when nothing is set)
	CHECK(fx::PlumeJson(fx::Plume()) == "auto");
	CHECK(fx::SoundJson(fx::Sound()) == "auto");
	CHECK(fx::LightJson(fx::Light()) == "auto");
	CHECK(fx::GimbalJson(fx::Gimbal()).is_null());
	// (fields equal to their defaults are left out)
	fx::Sound sd; sd.given = true;
	CHECK(fx::SoundJson(sd) == json::object());
	sd.pitch = 0.9;
	CHECK(fx::SoundJson(sd) == json({{"pitch", 0.9}}));
	fx::Light ld; ld.mode = "spec";
	CHECK(fx::LightJson(ld) == json::object());
	ld.range = 300;
	CHECK(fx::LightJson(ld) == json({{"range", 300.0}}));
	fx::Gimbal gd; gd.given = true; gd.range = 5;
	CHECK(fx::GimbalJson(gd) == json({{"range", 5.0}}));
	CHECK(fx::IsAuto(fx::PlumeJson(fx::Plume())));
	CHECK_FALSE(fx::IsAuto(fx::LightJson(ld)));
	// ... and read back as declared
	Thruster t;
	t.extra["sound"] = json::object();
	t.extra["light"] = json::object();
	fx::ThrusterFx tf = fx::ParseThruster(t);
	CHECK(tf.sound.given);
	CHECK(tf.light.mode == "spec");
	CHECK(tf.light.range == 200.0);
}

TEST_CASE("Bad engine look and sound keys are reported by path", "[VesselDefFx]")
{
	const char *bad = R"({
	  "format": 1, "class": "FxBad",
	  "parts": [ {"id": "core", "mass": 500, "inertia": [2, 2, 1]} ],
	  "tanks": [ {"id": "main", "capacity": 750} ],
	  "thrusters": [
	    {"id": "main", "pos": [0, 0, -4], "dir": [0, 0, 1], "thrust": 3e5, "isp": 3300, "tank": "main",
	     "exhausts": [ {"length": 8, "width": 1, "plume": {"scale": -1}} ],
	     "plume": {"type": "antimatter", "smoke": "lots", "light": "bright", "glow": 1},
	     "sound": {"pitch": 0},
	     "light": {"range": -5, "colour": [1, 1]},
	     "gimbal": {"range": 90, "anim": {"pitch": "nope", "roll": "x"}}} ],
	  "groups": {"main": ["main"]},
	  "sound": {"engine_level": 20, "rumble": "loud", "animations": {"nope": "gear"}, "bass": 1}
	})";
	VesselDef d;
	std::vector<Finding> f;
	REQUIRE(Parse(bad, d, f));
	Validate(d, f);
	CHECK(HasErrors(f));
	CHECK(Has(f, Finding::WARNING, "thrusters/main/plume/type"));     // (not the client's: it infers)
	CHECK(Has(f, Finding::ERROR, "thrusters/main/plume/smoke"));
	CHECK(Has(f, Finding::ERROR, "thrusters/main/plume/light"));
	CHECK(Has(f, Finding::WARNING, "thrusters/main/plume/glow"));
	CHECK(Has(f, Finding::ERROR, "thrusters/main/exhausts/#0/plume/scale"));
	CHECK(Has(f, Finding::ERROR, "thrusters/main/sound/pitch"));
	CHECK(Has(f, Finding::ERROR, "thrusters/main/light/range"));
	CHECK(Has(f, Finding::ERROR, "thrusters/main/light/colour"));
	CHECK(Has(f, Finding::ERROR, "thrusters/main/gimbal/range"));
	CHECK(Has(f, Finding::ERROR, "thrusters/main/gimbal/anim/pitch"));
	CHECK(Has(f, Finding::WARNING, "thrusters/main/gimbal/anim/roll"));
	CHECK(Has(f, Finding::ERROR, "sound/engine_level"));
	CHECK(Has(f, Finding::ERROR, "sound/rumble"));
	CHECK(Has(f, Finding::WARNING, "sound/animations"));   // (an animation's own "sound")
	CHECK(Has(f, Finding::WARNING, "sound/bass"));
}

TEST_CASE("A gimbal's single animation (stage 2) is read as its pitch", "[VesselDefFx]")
{
	Thruster t;
	t.id = "e";
	t.extra["gimbal"] = json::parse(R"({"range": 5, "anim": "tilt"})");
	std::vector<Finding> f;
	fx::ThrusterFx x = fx::ParseThruster(t, &f);
	CHECK(x.gimbal.animPitch == "tilt");
	CHECK(x.gimbal.animYaw.empty());
	CHECK(Has(f, Finding::WARNING, "thrusters/e/gimbal/anim"));
}
