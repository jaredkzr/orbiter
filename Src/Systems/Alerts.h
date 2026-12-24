// Ship systems engine: state-driven cautions and warnings, and the crew status
// that escalates from them when the "Systems failures" option is on.
#pragma once
#include "Description.h"
#include <map>
#include <string>
#include <vector>

namespace osys {

enum class AlertLevel { Caution, Warning };
struct Alert { std::string code; AlertLevel level; std::string text; };
enum class CrewStatus { Nominal, Impaired, Incapacitated };

struct AlertInputs {
	bool hasCrewVolume = false;                 // no crew volume: no cabin alerts, crew never harmed
	bool suited = false;                        // the crew in their suits: the cabin's air is no matter to them
	bool masked = false;                        // on oxygen masks: what is in the cabin's air is no matter, its pressure and heat are
	double smoke = 0;                           // 0 clear .. 1 dense
	std::vector<std::string> blownLoads;        // switched on, but their fuse has blown
	std::vector<Alert> alarms;                  // the ship's own
	double pO2 = 0, pCO2 = 0, pressure = 0, cabinTemp = 0;
	struct Bus { std::string id; bool powered; bool demand; };
	std::vector<Bus> buses;
	std::vector<std::pair<std::string, double>> batteries;   // id, state of charge
	std::vector<std::string> shedLoads;                      // switched on, but no power for them
	double o2Fraction = -1, h2Fraction = -1, n2Fraction = -1;                 // store fill; -1 = no such store
	struct Node { std::string id; double temp, maxTemp; };
	std::vector<Node> nodes;
	struct Reactor { std::string id; int state; bool hot; bool offOnBattery; bool inhibited = false, damage = false, ruined = false; }; // state: Electrical::RxState
	std::vector<Reactor> reactors;
};

class Alerts {
public:
	void Init(const Description& d);
	void Step(double dt, const AlertInputs& in, bool failuresEnabled);
	const std::vector<Alert>& Active() const { return active; }
	bool MasterCaution() const;
	bool MasterWarning() const;
	CrewStatus Crew() const { return crew; }
	std::string CrewReason() const { return reason; }
	void SetCrew(CrewStatus s, double impairT, double incapT, double clearT, const std::string& why = "");
	double ImpairTimer() const { return impairT; }
	double IncapTimer() const { return incapT; }
	double ClearTimer() const { return clearT; }

	static constexpr double kImpairAfter = 60, kIncapAfter = 120, kRecoverAfter = 30;

private:
	struct Limits { double caution, warning, impair, incap; bool below; const char* text; };
	double Get(const std::string& code, const char* level, double def) const;

	std::map<std::string, std::map<std::string, double>> overrides;
	std::vector<Alert> active;
	CrewStatus crew = CrewStatus::Nominal;
	std::string reason;
	double impairT = 0, incapT = 0, clearT = 0;
};

} // namespace osys
