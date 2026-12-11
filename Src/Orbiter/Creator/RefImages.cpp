// Copyright (c) the Orbiter fork contributors
// Licensed under the MIT License

// [refimg19] Shape mode's reference images (RefImages.h): a file's header read for its kind and size (PNG: the
// signature and IHDR chunk, ISO/IEC 15948; JPEG: the start-of-frame marker, ITU T.81), the scale, the copy into the
// ship's folder.

#include "RefImages.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <vector>

namespace creator {
namespace refimg {

namespace fs = std::filesystem;

namespace {
	uint32_t BE32 (const unsigned char *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
	unsigned BE16 (const unsigned char *b) { return (unsigned)b[0] << 8 | b[1]; }
	std::string Name (const std::string &path) { return fs::path (path).filename ().string (); }
	std::string Lower (std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a'); return s; }
}

bool Header (const std::string &path, std::string &kind, int &w, int &h, std::string &note)
{
	kind.clear (), w = h = 0;
	std::error_code ec;
	if (path.empty () || !fs::is_regular_file (fs::path (path), ec)) { note = "No such image: " + path; return false; }
	std::ifstream f (fs::path (path), std::ios::binary);
	if (!f) { note = "Cannot read " + Name (path); return false; }
	unsigned char b[32] = {};
	f.read ((char *)b, sizeof (b));
	std::streamsize n = f.gcount ();
	// a PNG: its signature, then the IHDR chunk with the width and height
	static const unsigned char SIG[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
	if (n >= 24 && std::equal (SIG, SIG + 8, b)) {
		if (b[12] != 'I' || b[13] != 'H' || b[14] != 'D' || b[15] != 'R') { note = Name (path) + " is not a PNG it can read (no header)"; return false; }
		kind = "png", w = (int)std::min<uint32_t> (BE32 (b + 16), 1u << 30), h = (int)std::min<uint32_t> (BE32 (b + 20), 1u << 30);
		return true;
	}
	// a JPEG: the start of image, then segments to the first start of frame (SOF0..SOF15 but DHT, JPG, DAC)
	if (n >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) {
		f.clear ();
		f.seekg (2);
		for (int guard = 0; guard < 4096 && f; guard++) {
			int c = f.get ();
			if (c != 0xFF) break;
			int m = f.get ();
			while (m == 0xFF) m = f.get ();
			if (m == EOF || m == 0xD9 || m == 0xDA) break;
			if (m == 0x01 || (m >= 0xD0 && m <= 0xD7)) continue;   // (no length)
			unsigned char lb[2];
			if (!f.read ((char *)lb, 2)) break;
			unsigned len = BE16 (lb);
			if (len < 2) break;
			if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
				unsigned char s[5];
				if (!f.read ((char *)s, 5)) break;
				kind = "jpg", h = (int)BE16 (s + 1), w = (int)BE16 (s + 3);
				return true;
			}
			f.seekg (len - 2, std::ios::cur);
		}
		note = Name (path) + " is not a JPEG it can read (no frame)";
		return false;
	}
	note = Name (path) + " is not an image (a PNG or a JPEG)";
	return false;
}

bool Load (const std::string &path, std::string &note)
{
	std::string kind;
	int w, h;
	if (!Header (path, kind, w, h, note)) return false;
	if (w <= 0 || h <= 0) { note = Name (path) + " has no size"; return false; }
	if (w > MAX_SIDE || h > MAX_SIDE) {
		note = Name (path) + " is " + std::to_string (w) + " x " + std::to_string (h) + " px: at most " + std::to_string (MAX_SIDE) + " a side";
		return false;
	}
	note.clear ();
	return true;
}

bool Calibrate (json &entry, const ImVec2 &a, const ImVec2 &b, double metres)
{
	double d = std::hypot ((double)b.x - a.x, (double)b.y - a.y);
	if (!(d >= 1.0) || !(metres > 0) || !std::isfinite (metres)) return false;
	entry["a"] = json::array ({ a.x, a.y });
	entry["b"] = json::array ({ b.x, b.y });
	entry["metres"] = metres;
	return true;
}

double MetresPerPixel (const json &entry)
{
	if (!entry.is_object () || !entry.contains ("a") || !entry.contains ("b") || !entry.contains ("metres")) return 0;
	const json &a = entry["a"], &b = entry["b"];
	if (!a.is_array () || !b.is_array () || a.size () != 2 || b.size () != 2 || !entry["metres"].is_number ()) return 0;
	double d = std::hypot (b[0].get<double> () - a[0].get<double> (), b[1].get<double> () - a[1].get<double> ());
	return d >= 1.0 ? entry["metres"].get<double> () / d : 0;
}

std::string Resolve (const std::string &file, const std::string &shipDir)
{
	fs::path p (file);
	if (p.is_absolute () || shipDir.empty ()) return file;
	return (fs::path (shipDir) / p).string ();
}

const json *Entries (const json &defExtra)
{
	if (!defExtra.is_object () || !defExtra.contains ("creator") || !defExtra["creator"].is_object ()) return nullptr;
	const json &c = defExtra["creator"];
	return c.contains ("refImages") && c["refImages"].is_object () ? &c["refImages"] : nullptr;
}

bool CopyIntoShip (json &defExtra, const std::string &shipDir, std::string &note)
{
	if (!Entries (defExtra)) return true;
	bool ok = true;
	for (auto &it : defExtra["creator"]["refImages"].items ()) {
		json &e = it.value ();
		if (!e.is_object () || !e.contains ("file") || !e["file"].is_string ()) continue;
		fs::path src (Resolve (e["file"].get<std::string> (), shipDir));
		std::string ext = Lower (src.extension ().string ());
		if (ext == ".jpeg") ext = ".jpg";
		std::string rel = "ref/" + it.key () + ext;
		fs::path dst = fs::path (shipDir) / rel;
		std::error_code ec;
		if (!fs::is_regular_file (src, ec)) {
			note += (note.empty () ? "" : "; ") + std::string ("reference image not found: ") + src.string ();
			ok = false;
			continue;
		}
		if (!fs::exists (dst, ec) || !fs::equivalent (src, dst, ec)) {
			fs::create_directories (dst.parent_path (), ec);
			fs::copy_file (src, dst, fs::copy_options::overwrite_existing, ec);
			if (ec) { note += (note.empty () ? "" : "; ") + std::string ("could not copy ") + src.string () + ": " + ec.message (); ok = false; continue; }
		}
		e["file"] = rel;
	}
	return ok;
}

} // namespace refimg
} // namespace creator
