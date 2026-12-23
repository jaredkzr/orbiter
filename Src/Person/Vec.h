// Vec's arithmetic (inside the library)
#pragma once
#include "Solids.h"
#include <cmath>

namespace person {
inline Vec operator+ (const Vec &a, const Vec &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator- (const Vec &a, const Vec &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator* (const Vec &a, double k) { return {a.x * k, a.y * k, a.z * k}; }
inline double Dot (const Vec &a, const Vec &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec Cross (const Vec &a, const Vec &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double Len (const Vec &a) { return std::sqrt (Dot (a, a)); }
}
