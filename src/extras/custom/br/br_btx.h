// KTX 1 textures in BR archives. Keep parsing independent of the GL context.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace br {

enum class BtxCodec { Astc, Rgba8, Rgb8, Rgba4, Rgb565Rev, Etc1 };

struct BtxLevel {
	uint32_t width, height, bytes;
	size_t offset;
};

struct BtxInfo {
	BtxCodec codec;
	uint32_t width, height, mipLevels, glInternalFormat;
	uint32_t astcBlockX, astcBlockY;
	BtxLevel levels[15]; // maximum 16384 x 16384
};

inline uint32_t BtxU32(const uint8_t *p)
{
	return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

inline bool ParseBtxHeader(const void *data, size_t size, BtxInfo *out)
{
	static const uint8_t id[] = { 0xAB,'K','T','X',' ','1','1',0xBB,13,10,26,10 };
	if (!data || !out || size < 64)
		return false;
	const uint8_t *base = static_cast<const uint8_t *>(data);
	// BR prefixes the KTX container with four bytes of flags.
	const size_t start = !memcmp(base, id, sizeof(id)) ? 0 : 4;
	if (size < start + 64 || memcmp(base + start, id, sizeof(id)))
		return false;
	const uint8_t *p = base + start;
	if (BtxU32(p + 12) != 0x04030201 || BtxU32(p + 44) > 1 ||
	    BtxU32(p + 48) || BtxU32(p + 52) != 1)
		return false;

	const uint32_t type = BtxU32(p + 16), typeSize = BtxU32(p + 20), format = BtxU32(p + 24);
	const uint32_t internal = BtxU32(p + 28), kv = BtxU32(p + 60);
	BtxInfo info = {};
	info.glInternalFormat = internal;
	info.width = BtxU32(p + 36);
	info.height = BtxU32(p + 40);
	info.mipLevels = BtxU32(p + 56);
	if (!info.mipLevels)
		info.mipLevels = 1;
	if (!info.width || !info.height || info.width > 16384 || info.height > 16384 ||
	    info.mipLevels > 15 || kv > size - start - 64 || (kv & 3))
		return false;

	uint32_t bpp = 0;
	if (!type && typeSize == 1 && internal >= 0x93B0 && internal <= 0x93BD) {
		static const uint8_t blocks[][2] = {
			{4,4}, {5,4}, {5,5}, {6,5}, {6,6}, {8,5}, {8,6},
			{8,8}, {10,5}, {10,6}, {10,8}, {10,10}, {12,10}, {12,12}
		};
		info.codec = BtxCodec::Astc;
		info.astcBlockX = blocks[internal - 0x93B0][0];
		info.astcBlockY = blocks[internal - 0x93B0][1];
	} else if (!type && typeSize == 1 && internal == 0x8D64) {
		info.codec = BtxCodec::Etc1;
	} else if (type == 0x1401 && typeSize == 1 && format == 0x1908 && internal == 0x8058) {
		info.codec = BtxCodec::Rgba8;
		bpp = 4;
	} else if (type == 0x1401 && typeSize == 1 && format == 0x1907 && internal == 0x8051) {
		info.codec = BtxCodec::Rgb8;
		bpp = 3;
	} else if (type == 0x8033 && typeSize == 2 && format == 0x1908 && internal == 0x8056) {
		info.codec = BtxCodec::Rgba4;
		bpp = 2;
	} else if (type == 0x8364 && typeSize == 2 && format == 0x1907 && internal == 0x8D62) {
		info.codec = BtxCodec::Rgb565Rev;
		bpp = 2;
	} else {
		return false;
	}

	size_t pos = start + 64 + kv;
	uint32_t w = info.width, h = info.height;
	for (uint32_t i = 0; i < info.mipLevels; i++) {
		if (size - pos < 4)
			return false;
		uint32_t bytes = BtxU32(base + pos);
		pos += 4;
		uint32_t expected = w * h * bpp;
		if (!bpp) {
			const uint32_t bx = info.codec == BtxCodec::Astc ? info.astcBlockX : 4;
			const uint32_t by = info.codec == BtxCodec::Astc ? info.astcBlockY : 4;
			expected = ((w + bx - 1) / bx) * ((h + by - 1) / by) * (info.codec == BtxCodec::Astc ? 16 : 8);
		}
		if (bytes != expected || bytes > size - pos)
			return false;
		info.levels[i] = BtxLevel{w, h, bytes, pos};
		pos += bytes;
		if (i + 1 < info.mipLevels) {
			if (w == 1 && h == 1)
				return false;
			const size_t pad = (4 - (bytes & 3)) & 3;
			if (pad > size - pos)
				return false;
			pos += pad;
		}
		w = w > 1 ? w / 2 : 1;
		h = h > 1 ? h / 2 : 1;
	}
	*out = info;
	return true;
}

} // namespace br
