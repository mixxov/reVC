// br_mod.cpp — see br_mod.h
#include "br_mod.h"

#include <cstring>

#include "br_log.h"

namespace br {

static inline uint32_t rd32(const uint8_t *p)
{
	uint32_t v;
	memcpy(&v, p, 4);
	return v;
}

static inline void wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

static inline uint32_t ror32(uint32_t x, int r) { return (x >> r) | (x << (32 - r)); }

static void TeaDecrypt(uint8_t *data, uint32_t len, const uint32_t k[4], uint32_t rounds)
{
	const uint32_t delta = 0x9E3779B9;
	for (uint32_t off = 0; off + 8 <= len; off += 8) {
		uint32_t v0 = rd32(data + off);
		uint32_t v1 = rd32(data + off + 4);
		uint32_t sum = delta * rounds;
		for (uint32_t r = 0; r < rounds; r++) {
			v1 -= ((k[2] + (v0 << 4)) ^ (k[3] + (v0 >> 5))) ^ (v0 + sum);
			uint32_t s2 = sum + v1;
			sum -= delta;
			v0 -= ((k[0] + (v1 << 4)) ^ s2) ^ (k[1] + (v1 >> 5));
		}
		wr32(data + off, v0);
		wr32(data + off + 4, v1);
	}
}

static void ModKey(int variant, uint32_t key[4], uint32_t &rounds)
{
	int kv = variant % 5;
	int rv = variant / 5;
	rounds = rv == 0 ? 8 : (rv == 1 ? 16 : 32);
	for (int i = 0; i < 4; i++) {
		uint32_t t = MOD_KEY_RAW[i];
		switch (kv) {
		default:
		case 0: key[i] = ror32(t ^ MOD_KEY_XOR, 19); break;
		case 1: key[i] = t; break;
		case 2: key[i] = t ^ MOD_KEY_XOR; break;
		case 3: key[i] = ror32(t, 19); break;
		case 4: key[i] = ror32(t ^ MOD_KEY_XOR, 13); break;
		}
	}
}

static uint32_t LibidToVersion(uint32_t libid)
{
	if (libid & 0xFFFF0000)
		return (((libid >> 14) & 0x3FF00) + 0x30000) | ((libid >> 16) & 0x3F);
	return libid << 8;
}

bool IsBrMod(const uint8_t *buf, size_t size)
{
	return size >= MOD_HDR && rd32(buf) == MOD_MAGIC;
}

bool LooksLikeRwStream(const uint8_t *p, size_t size)
{
	if (size < 12)
		return false;
	uint32_t id = rd32(p);
	uint32_t sz = rd32(p + 4);
	uint32_t lib = rd32(p + 8);
	if (id != BR_RW_CLUMP && id != BR_RW_UVANIMDICT)
		return false;
	if (sz < 12 || sz > 512u * 1024 * 1024)
		return false;
	uint32_t v = LibidToVersion(lib);
	return v >= 0x30000 && v <= 0x3FFFF;
}

int DetectKeyVariant(const uint8_t *buf, size_t size)
{
	if (size < MOD_HDR + 16)
		return -1;
	if (LooksLikeRwStream(buf + MOD_HDR, size - MOD_HDR))
		return -2;
	for (int v = 0; v < MOD_KEY_VARIANTS; v++) {
		uint8_t t[16];
		memcpy(t, buf + MOD_HDR, 16);
		uint32_t key[4], rounds;
		ModKey(v, key, rounds);
		TeaDecrypt(t, 16, key, rounds);
		if (LooksLikeRwStream(t, 16))
			return v;
	}
	return -1;
}

bool DecryptMod(const uint8_t *buf, size_t size, std::vector<uint8_t> &out, int *variantOut)
{
	if (!IsBrMod(buf, size))
		return false;

	uint32_t length = rd32(buf + 4);
	uint32_t nBlocks = rd32(buf + 8);
	uint32_t enc = nBlocks * MOD_BLOCK;
	if (MOD_HDR + enc > size)
		enc = (uint32_t)(size - MOD_HDR);
	if (MOD_HDR + length > size)
		length = (uint32_t)(size - MOD_HDR);

	int variant = DetectKeyVariant(buf, size);
	if (variantOut)
		*variantOut = variant;

	out.assign(buf + MOD_HDR, buf + MOD_HDR + length);

	if (variant >= 0) {
		uint32_t key[4], rounds;
		ModKey(variant, key, rounds);
		// Decrypt only whole 0x800 blocks that fit into the payload.
		uint32_t limit = enc < length ? enc : length;
		for (uint32_t off = 0; off + MOD_BLOCK <= limit; off += MOD_BLOCK)
			TeaDecrypt(&out[off], MOD_BLOCK, key, rounds);
	}
	return true;
}

static bool IsContainer(uint32_t id)
{
	switch (id) {
	case BR_RW_EXTENSION:
	case BR_RW_CAMERA:
	case BR_RW_TEXTURE:
	case BR_RW_MATERIAL:
	case BR_RW_MATLIST:
	case BR_RW_FRAMELIST:
	case BR_RW_GEOMETRY:
	case BR_RW_CLUMP:
	case BR_RW_LIGHT:
	case BR_RW_ATOMIC:
	case BR_RW_GEOMLIST:
	case BR_RW_UVANIMDICT:
		return true;
	default:
		return false;
	}
}

// BR: next = off + 12 + size.  Standard RW: next = off + size.
// We rewrite size to size+12 (in place) walking the tree.
static bool FixRange(std::vector<uint8_t> &buf, size_t start, size_t end, int depth)
{
	if (depth > 16)
		return false;
	size_t p = start;
	while (p + 12 <= end) {
		uint32_t id = rd32(&buf[p]);
		uint32_t sz = rd32(&buf[p + 4]);
		if (id == 0 && sz == 0)
			break; // zero padding
		if (sz == 0) {
			// Empty Extension/other chunk: legal in BR streams. Its size
			// becomes just the 12-byte header in standard RW.
			wr32(&buf[p + 4], 12);
			p += 12;
			continue;
		}
		if (p + 12 + sz > end)
			return false;
		// standard-RW size includes the 12-byte header
		wr32(&buf[p + 4], sz + 12);
		if (IsContainer(id)) {
			if (!FixRange(buf, p + 12, p + 12 + sz, depth + 1))
				return false;
		}
		p += 12 + sz;
	}
	return true;
}

bool NormalizeRwSizes(std::vector<uint8_t> &buf, size_t length)
{
	if (length > buf.size())
		length = buf.size();
	if (length < 12)
		return false;
	return FixRange(buf, 0, length, 0);
}

static const char *ChunkName(uint32_t id)
{
	switch (id) {
	case BR_RW_STRUCT: return "Struct";
	case BR_RW_STRING: return "String";
	case BR_RW_EXTENSION: return "Extension";
	case BR_RW_CAMERA: return "Camera";
	case BR_RW_TEXTURE: return "Texture";
	case BR_RW_MATERIAL: return "Material";
	case BR_RW_MATLIST: return "MatList";
	case BR_RW_FRAMELIST: return "FrameList";
	case BR_RW_GEOMETRY: return "Geometry";
	case BR_RW_CLUMP: return "Clump";
	case BR_RW_LIGHT: return "Light";
	case BR_RW_ATOMIC: return "Atomic";
	case BR_RW_GEOMLIST: return "GeomList";
	case BR_RW_UVANIMDICT: return "UVAnimDict";
	default: return "?";
	}
}

static void DumpRange(const uint8_t *p, size_t size, int depth, int maxDepth)
{
	size_t off = 0;
	while (off + 12 <= size) {
		uint32_t id = rd32(p + off);
		uint32_t sz = rd32(p + off + 4);
		if (id == 0 && sz == 0)
			break;
		if (sz == 0 || off + 12 + sz > size)
			break;
		BRLOG("%*s%2d %-10s size=%u\n", depth * 2, "", depth, ChunkName(id), sz);
		if (IsContainer(id) && depth + 1 < maxDepth)
			DumpRange(p + off + 12, sz, depth + 1, maxDepth);
		off += 12 + sz;
	}
}

void DumpChunkTree(const uint8_t *p, size_t size, int maxDepth)
{
	DumpRange(p, size, 0, maxDepth);
}

} // namespace br
