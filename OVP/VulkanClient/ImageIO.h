// Copyright (c) Martin Schweiger
// Licensed under the MIT License

// =======================================================================
// Reading and writing image files (PNG)
// =======================================================================

#ifndef __IMAGEIO_H
#define __IMAGEIO_H

#include <cstdint>
#include <string>
#include <vector>

namespace image {

	/// Read a PNG file into 8-bit RGBA pixels (rows top to bottom).
	/// Supports 8-bit greyscale, greyscale+alpha, RGB, RGBA and palette images (non-interlaced).
	bool ReadPNG (const std::string &path, uint32_t &w, uint32_t &h, std::vector<uint8_t> &rgba);

	/// Read a JPEG file into 8-bit RGBA pixels (rows top to bottom)
	bool ReadJPG (const std::string &path, uint32_t &w, uint32_t &h, std::vector<uint8_t> &rgba);

	/// Write 8-bit RGB pixels (rows top to bottom) as a PNG file
	/// fast: quick compression (larger files), e.g. for video frames
	bool WritePNG (const std::string &path, uint32_t w, uint32_t h, const uint8_t *rgb, bool fast = false);
	/// An RGB image as a baseline JPEG (quality 1..100)
	bool WriteJPG (const std::string &path, uint32_t w, uint32_t h, const uint8_t *rgb, int quality = 85);
	/// An RGB image cropped about its centre to the aspect of w x h and
	/// filtered down to that size (an area average; w, h no larger than the source)
	std::vector<uint8_t> Scaled (const uint8_t *rgb, uint32_t sw, uint32_t sh, uint32_t w, uint32_t h);

} // namespace image

#endif // !__IMAGEIO_H
