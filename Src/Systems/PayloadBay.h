// A ship's payload bay: the payloads it can take (a JSON file each), what lies
// where, and what that adds up to. No Orbiter: the vessel attaches the payloads,
// the window draws them. The bay counts in sections of 1 m, 0 the foremost.
#pragma once
#include <string>
#include <vector>

namespace osys {

class Stores;

// a line of a payload's drawing [m]: u from its front end, q across (from above) or height (from the side)
struct PayloadShape {
	enum class Kind { Rect, Circle } kind = Kind::Rect;
	enum class Style { Body, Fill, Line } style = Style::Body;
	double u0 = 0, q0 = 0, u1 = 0, q1 = 0, r = 0;  // rect: two corners and the corner radius; circle: centre (u0, q0) and radius
};

// What a payload shows and offers on the cockpit's payload section (its file's "panel"). Channels and actions are the payload
// vessel's own (oapiVesselChannel, oapiVesselAction), with "ship:" before them the ship's.
struct PayloadLine {                  // a line of its display
	std::string label, channel, unit;
	double scale = 1, offset = 0;     // shown: value * scale + offset
	int digits = 0;
	double full = 0;                  // the shown value of a full bar, 0: no bar
	std::vector<std::string> names;   // instead of a number: names[value]
	std::string text;                 // instead of the channel: a text the ship has ("ship:warp:target")
	std::string when, caution;        // channels, over 0: the line is shown at all (empty: always); its value is amber
};
struct PayloadKey {                   // a key beside it
	std::vector<std::string> label;   // more than one: label[value of `by`]
	std::string by, action;
	std::string lit, ready;           // its light, and whether it can be done now (channels, over 0: yes); empty: dark, always
};

struct PayloadType {
	std::string id, name, note, mesh;
	int length = 1;                   // sections
	double mass = 0;                  // [kg] with all it holds
	double cg = 0;                    // [m] its centre of mass from its front end
	bool releasable = false;          // by its cargo key in flight
	bool atAirlock = false;           // stands at the front, open to the airlock
	bool warp = false;                // a warp drive: worked by the ship it is aboard
	std::string systems;              // a description of ship systems of its own (Description.h), empty: none
	int beds = 0;
	double food = 0;                  // [person days] of food and water
	double o2 = 0, hydrogen = 0;      // [kg], part of the mass
	std::vector<PayloadShape> top, side;
	static constexpr int LINES = 12, KEYS = 5;      // (of the lines, the first ROWS whose time it is)
	static constexpr int ROWS = 5;
	std::vector<PayloadLine> lines;
	std::vector<PayloadKey> keys;
};

// the payload's body in the bay [m]: across +-half, height y0..y1, u0..u1 from its front end (from its drawings' bodies)
struct PayloadBox { double half = 0, y0 = 0, y1 = 0, u0 = 0, u1 = 0; };
PayloadBox BodyBox (const PayloadType &t);

bool LoadPayload (const std::string &jsonText, PayloadType &out, std::string &error);
// every *.json of a folder, by name; a bad file is left out and named in errors
std::vector<PayloadType> LoadPayloadFolder (const std::string &path, std::vector<std::string> &errors);

struct BayItem { std::string type; int at = 0; double food = 0, o2 = 0, hydrogen = 0; int key = 0; int from = -1; };   // with what is left in it; key: 1 to 4 from the front, as loaded; from: in a changed load, the section of the bay it stood at (-1: new)

class PayloadBay {
public:
	enum class Why { Fits, Unknown, Full, FrontTaken, Aboard, NoRoom };

	PayloadBay (std::vector<PayloadType> types, double frontZ, int sections = 5, int maxItems = 4);
	const std::vector<PayloadType> &Types () const { return types; }
	const PayloadType *Type (const std::string &id) const;
	const std::vector<BayItem> &Items () const { return items; }   // from the front
	int ByKey (int key) const;                                         // the item with this release key, -1: none (any more)
	int Sections () const { return sections; }

	bool Fits (const std::string &type, int at, int skip = -1) const;  // skip: an item that does not count (the one being moved)
	int Place (const std::string &type) const;                         // the foremost place it fits, -1: none
	Why Refusal (const std::string &type) const;
	bool Add (const std::string &type, int at);
	bool Move (int item, int at);                                      // (the item's number may change: from the front)
	int Step (int item, int dir) const;                                // the next place it fits towards dir, -1: none
	bool Remove (int item);
	void Clear () { items.clear (); }

	double ItemMass (const BayItem &i) const;                          // [kg] with what is left in it
	double Mass () const;                                              // [kg]
	double MomentZ () const;                                           // [kg m] about the ship's origin
	double MomentY () const;                                           // [kg m] above the ship's axis (the middle of each one's body)
	int Beds () const;
	double Food () const;
	double O2 () const;
	double Hydrogen () const;
	// how long food, water and oxygen last [days]; shipFood [person days], shipO2 [kg]: the ship's own. No people: 0
	double SupplyDays (int people, double shipFood, double shipO2) const;

	// what is left in the payloads goes into the ship: the engine's o2 and food stores are kept full
	void Feed (Stores &ship);
	double TakeHydrogen (double kg);                                   // returns what was there
	void SetContents (int at, const BayItem &from);                    // the payload at this section holds what that one does

	std::vector<std::string> SaveContents () const;                    // "<section> <food> <o2> <hydrogen> <key>" of each not as loaded
	bool LoadContents (const std::string &line);                       // after Load

	// changing a load: a copy of the bay after Begin; then its payloads know which of the bay's they are
	void Begin () { for (auto &i : items) i.from = i.at; }
	void Keep (const PayloadBay &bay);                                 // new payloads become the bay's own of their type, as far as there are any left
	bool Follow (const PayloadBay &bay);                               // what is left in them as in the bay now; false: the bay no longer has one of them
	bool Changed (const PayloadBay &bay) const;
	std::string SaveChange () const;                                   // "<id> <section> <from> ...", empty: "EMPTY"
	bool LoadChange (const std::string &line, std::string &error);     // all or nothing, as Load

	std::string Save () const;                                         // "living_module 0 supply_pack 3", empty: "EMPTY"
	bool Load (const std::string &line, std::string &error);           // all or nothing: a bad line leaves the bay as it is

private:
	void Sort ();
	bool Read (const std::string &line, bool from, std::string &error);
	double Take (double BayItem::*what, double amount);
	template<class F> double Sum (F f) const { double s = 0; for (auto &i : items) s += f (i); return s; }
	std::vector<PayloadType> types;
	std::vector<BayItem> items;
	double frontZ;
	int sections, maxItems;
};

} // namespace osys
