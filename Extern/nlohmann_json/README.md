# nlohmann/json (vendored)

JSON for Modern C++, single-header release v3.11.3 (MIT, see LICENSE.MIT).

- `nlohmann/json.hpp`: the release asset
  https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp
  SHA-256 9bea4c8066ef4a1c206b2be5a36302f8926f7fdc6087af5d20b417d0cf103ea6
  (as published in the release notes).
- `LICENSE.MIT`: from the v3.11.3 tag.

Used only by the vessel-definition sources (Src/Orbiter/VesselDef*.cpp,
GenericVessel.cpp) and their tests; it is header-only, so there is no
CMake target: those sources add this directory to their include path.
