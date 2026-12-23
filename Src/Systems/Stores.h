// Ship systems engine: named stores (O2, H2, APU fuel, ...) with clamped draw/add.
// Propellant stays in Orbiter's tanks; the host mirrors it if a source needs it.
#pragma once
#include "Description.h"
#include <string>
#include <vector>

namespace osys {

class Stores {
public:
	void Init(const std::vector<StoreDesc>& descs);
	int Find(const std::string& id) const;            // -1 if unknown
	int FindKind(const std::string& kind) const;      // first store of a kind, -1 if none
	double Mass(int i) const;
	double Capacity(int i) const;
	double Draw(int i, double kg);                     // returns what was taken (<= request, <= mass)
	double Add(int i, double kg);                      // returns what fitted
	void SetMass(int i, double kg);                    // clamped to [0, capacity]
	double TotalMass() const;                          // [kg]; without food: [person days], and its mass stays aboard as waste
	size_t Count() const { return items.size(); }
	const std::string& Id(int i) const { return items[i].id; }

private:
	struct Item { std::string id, kind; double capacity, mass; };
	bool Valid(int i) const { return i >= 0 && i < (int)items.size(); }
	std::vector<Item> items;
};

} // namespace osys
