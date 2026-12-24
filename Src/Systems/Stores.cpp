// Ship systems engine: stores.
#include "Stores.h"
#include <algorithm>

namespace osys {

void Stores::Init(const std::vector<StoreDesc>& descs)
{
	items.clear();
	for (const auto& d : descs)
		items.push_back({d.id, d.kind, d.capacity, std::clamp(d.initial, 0.0, 1.0) * d.capacity});
}

int Stores::Find(const std::string& id) const
{
	for (size_t i = 0; i < items.size(); i++) if (items[i].id == id) return (int)i;
	return -1;
}

int Stores::FindKind(const std::string& kind) const
{
	for (size_t i = 0; i < items.size(); i++) if (items[i].kind == kind) return (int)i;
	return -1;
}

double Stores::Mass(int i) const { return Valid(i) ? items[i].mass : 0; }
double Stores::Capacity(int i) const { return Valid(i) ? items[i].capacity : 0; }

double Stores::Draw(int i, double kg)
{
	if (!Valid(i) || !(kg > 0)) return 0;
	double t = std::min(kg, items[i].mass);
	items[i].mass -= t;
	if (items[i].mass < 0) items[i].mass = 0;
	return t;
}

double Stores::Add(int i, double kg)
{
	if (!Valid(i) || !(kg > 0)) return 0;
	double t = std::min(kg, items[i].capacity - items[i].mass);
	items[i].mass += t;
	return t;
}

void Stores::SetMass(int i, double kg)
{
	if (Valid(i)) items[i].mass = std::clamp(kg, 0.0, items[i].capacity);
}

double Stores::TotalMass() const
{
	double m = 0;
	for (const auto& it : items) if (it.kind != "food") m += it.mass;
	return m;
}

} // namespace osys
