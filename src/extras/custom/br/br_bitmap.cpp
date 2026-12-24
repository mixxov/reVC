#include "br_bitmap.h"
#include "br_btx.h"
#include "br_catalog.h"

#include <cstring>
#include <string>

namespace br {

bool DecodeBtxArgb(const char *name, int *width, int *height, std::vector<uint32_t> &pixels)
{
	if (!name || !*name || !width || !height)
		return false;

	std::string stem(name);
	if (stem.size() > 4 && stem.compare(stem.size() - 4, 4, ".btx") == 0)
		stem.resize(stem.size() - 4);

	std::vector<uint8_t> raw;
	if (!GetCatalog().Read((stem + ".btx").c_str(), raw))
		return false;

	BtxInfo info;
	if (!ParseBtxHeader(raw.data(), raw.size(), &info))
		return false;
	if (info.codec != BtxCodec::Rgba8 && info.codec != BtxCodec::Rgb8 &&
	    info.codec != BtxCodec::Rgba4 && info.codec != BtxCodec::Rgb565Rev)
		return false;

	const BtxLevel &lv = info.levels[0];
	const uint8_t *src = raw.data() + lv.offset;
	const uint32_t n = lv.width * lv.height;
	pixels.resize(n);
	uint32_t *dst = pixels.data();

	switch (info.codec) {
	case BtxCodec::Rgba8:
		for (uint32_t i = 0; i < n; i++, src += 4)
			dst[i] = (uint32_t(src[3]) << 24) | (uint32_t(src[0]) << 16) |
			         (uint32_t(src[1]) << 8) | uint32_t(src[2]);
		break;
	case BtxCodec::Rgb8:
		for (uint32_t i = 0; i < n; i++, src += 3)
			dst[i] = 0xFF000000u | (uint32_t(src[0]) << 16) |
			         (uint32_t(src[1]) << 8) | uint32_t(src[2]);
		break;
	case BtxCodec::Rgba4:
		for (uint32_t i = 0; i < n; i++, src += 2) {
			const uint16_t v = uint16_t(src[0] | (src[1] << 8));
			const uint8_t r = uint8_t(((v >> 12) & 0xF) * 17);
			const uint8_t g = uint8_t(((v >> 8) & 0xF) * 17);
			const uint8_t b = uint8_t(((v >> 4) & 0xF) * 17);
			const uint8_t a = uint8_t((v & 0xF) * 17);
			dst[i] = (uint32_t(a) << 24) | (uint32_t(r) << 16) |
			         (uint32_t(g) << 8) | uint32_t(b);
		}
		break;
	case BtxCodec::Rgb565Rev:
		for (uint32_t i = 0; i < n; i++, src += 2) {
			const uint16_t v = uint16_t(src[0] | (src[1] << 8));
			const uint8_t r = uint8_t(((v >> 11) & 0x1F) * 255 / 31);
			const uint8_t g = uint8_t(((v >> 5) & 0x3F) * 255 / 63);
			const uint8_t b = uint8_t((v & 0x1F) * 255 / 31);
			dst[i] = 0xFF000000u | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
		}
		break;
	default:
		return false;
	}

	*width = (int)lv.width;
	*height = (int)lv.height;
	return true;
}

} // namespace br
