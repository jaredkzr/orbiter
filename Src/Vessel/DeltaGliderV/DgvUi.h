// The look of the DeltaGlider V's windows (ImGui)
#pragma once
#include "imgui.h"
#include <cmath>
namespace dgvui {
// an sRGB colour (the user interface is drawn into an sRGB target, which takes linear values)
inline ImVec4 Colour (unsigned rgb, float alpha = 1)
{
	auto lin = [](unsigned c) { const float v = (c & 255) / 255.0f; return v <= 0.04045f ? v / 12.92f : std::pow ((v + 0.055f) / 1.055f, 2.4f); };
	return ImVec4 (lin (rgb >> 16), lin (rgb >> 8), lin (rgb), alpha);
}
inline ImU32 Ink (unsigned rgb, float alpha = 1) { return ImGui::ColorConvertFloat4ToU32 (Colour (rgb, alpha)); }

const unsigned PAPER = 0x0C1322, TEXT = 0xE6ECF5, DIM = 0x8F9DB8, FAINT = 0x56637D, ACCENT = 0x4CC3FF, CAUTION = 0xFFB020, WARNING = 0xFF5A5A, GOOD = 0x3DDC97;

inline float Unit () { return ImGui::GetFontSize () / 15; }           // a pixel of the design
}
