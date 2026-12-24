// br_zip.cpp — see br_zip.h
#include "br_zip.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "br_log.h"

// zlib is only linked into the Android build (see src/CMakeLists.txt). Keep the
// module compilable without it so the desktop build stays green: without zlib
// only "stored" members can be extracted, deflate members are rejected.
#if defined(BR_HAVE_ZLIB)
#include <zlib.h>
#endif

namespace br {

static inline uint16_t rd16(const uint8_t *p)
{
	uint16_t v;
	memcpy(&v, p, 2);
	return v;
}

static inline uint32_t rd32(const uint8_t *p)
{
	uint32_t v;
	memcpy(&v, p, 4);
	return v;
}

std::string ZipNormalizeName(const char *name)
{
	std::string s(name ? name : "");
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '\\')
			s[i] = '/';
		if (s[i] >= 'A' && s[i] <= 'Z')
			s[i] = (char)(s[i] - 'A' + 'a');
	}
	// A mesh and its texture can have the same stem in separate archives.
	return s;
}

ZipArchive::~ZipArchive() { Close(); }

void ZipArchive::Close()
{
	if (m_file) {
		fclose(m_file);
		m_file = nullptr;
	}
	m_wrapped = false;
	m_entries.clear();
	m_byName.clear();
}

// Positional XOR: applied by absolute file offset, so random access is free.
bool ZipArchive::ReadRaw(uint64_t off, void *dst, size_t n)
{
	if (!m_file)
		return false;
	if (fseek(m_file, (long)off, SEEK_SET) != 0)
		return false;
	size_t r = fread(dst, 1, n, m_file);
	if (r != n)
		return false;
	if (m_wrapped && !m_key.empty()) {
		uint8_t *p = (uint8_t *)dst;
		for (size_t i = 0; i < n; i++)
			p[i] ^= m_key[(size_t)((off + i) % m_key.size())];
	}
	return true;
}

static bool LoadCommonKey(std::vector<uint8_t> &key)
{
	// Never hard-coded: the key ships with the user's data, not with the repo.
	if (const char *env = getenv("BR_COMMON_KEY")) {
		size_t l = strlen(env);
		if (l > 0) {
			key.assign(env, env + l);
			return true;
		}
	}
	// Fallback: <storage>/br_common.key (plain 20 bytes).
	if (const char *root = getenv("STORAGE_ROOT")) {
		std::string p = std::string(root) + "/br_common.key";
		FILE *f = fopen(p.c_str(), "rb");
		if (f) {
			uint8_t buf[64];
			size_t n = fread(buf, 1, sizeof(buf), f);
			fclose(f);
			if (n > 0) {
				key.assign(buf, buf + n);
				return true;
			}
		}
	}
	return false;
}

bool ZipArchive::Open(const char *path)
{
	Close();
	m_file = fopen(path, "rb");
	if (!m_file)
		return false;

	uint8_t sig[4] = {0, 0, 0, 0};
	// First try plain.
	if (fseek(m_file, 0, SEEK_SET) == 0 && fread(sig, 1, 4, m_file) == 4) {
		if (memcmp(sig, "PK\x03\x04", 4) == 0 || memcmp(sig, "PK\x05\x06", 4) == 0) {
			m_wrapped = false;
			if (ParseCentralDirectory())
				return true;
			Close();
			return false;
		}
	}

	// Not plain: try the positional XOR (common.bpc / common.zip).
	m_wrapped = true;
	if (!LoadCommonKey(m_key)) {
		// No key available: report open, but every read will fail.
		Close();
		return false;
	}
	if (!ReadRaw(0, sig, 4) || memcmp(sig, "PK\x03\x04", 4) != 0) {
		Close();
		return false;
	}
	if (ParseCentralDirectory())
		return true;
	Close();
	return false;
}

bool ZipArchive::ParseCentralDirectory()
{
	if (fseek(m_file, 0, SEEK_END) != 0)
		return false;
	long fsz = ftell(m_file);
	if (fsz < 22)
		return false;

	// EOCD is in the last 64 KiB + 22 bytes.
	long scan = fsz < (64 * 1024 + 22) ? fsz : (64 * 1024 + 22);
	long base = fsz - scan;
	std::vector<uint8_t> tail((size_t)scan);
	if (!ReadRaw((uint64_t)base, tail.data(), tail.size()))
		return false;

	long eocd = -1;
	for (long i = (long)tail.size() - 22; i >= 0; i--) {
		if (rd32(&tail[i]) == 0x06054b50) {
			eocd = i;
			break;
		}
	}
	if (eocd < 0)
		return false;

	uint16_t total = rd16(&tail[eocd + 10]);
	uint32_t cdSize = rd32(&tail[eocd + 12]);
	uint32_t cdOff = rd32(&tail[eocd + 16]);
	if (cdSize == 0 || cdSize > 64u * 1024 * 1024)
		return false;

	std::vector<uint8_t> cd(cdSize);
	if (!ReadRaw(cdOff, cd.data(), cd.size()))
		return false;

	size_t p = 0;
	m_entries.clear();
	m_byName.clear();
	for (uint16_t i = 0; i < total && p + 46 <= cd.size(); i++) {
		if (rd32(&cd[p]) != 0x02014b50)
			break;
		ZipEntry e;
		e.method = rd16(&cd[p + 10]);
		e.crc32 = rd32(&cd[p + 16]);
		e.compressedSize = rd32(&cd[p + 20]);
		e.uncompressedSize = rd32(&cd[p + 24]);
		uint16_t nameLen = rd16(&cd[p + 28]);
		uint16_t extraLen = rd16(&cd[p + 30]);
		uint16_t cmtLen = rd16(&cd[p + 32]);
		e.localHeaderOffset = rd32(&cd[p + 42]);
		if (p + 46 + nameLen > cd.size())
			break;
		e.name.assign((const char *)&cd[p + 46], nameLen);
		p += 46 + nameLen + extraLen + cmtLen;

		std::string key = ZipNormalizeName(e.name.c_str());
		if (m_byName.find(key) == m_byName.end()) {
			m_byName[key] = m_entries.size();
			m_entries.push_back(e);
		}
	}
	return !m_entries.empty();
}

const ZipEntry *ZipArchive::Find(const char *name) const
{
	std::string key = ZipNormalizeName(name);
	auto it = m_byName.find(key);
	if (it == m_byName.end())
		return nullptr;
	return &m_entries[it->second];
}

bool ZipArchive::Read(const ZipEntry &e, std::vector<uint8_t> &out)
{
	// Local header: 30 bytes + name + extra.
	uint8_t lh[30];
	if (!ReadRaw(e.localHeaderOffset, lh, 30))
		return false;
	if (rd32(lh) != 0x04034b50)
		return false;
	uint16_t nameLen = rd16(&lh[26]);
	uint16_t extraLen = rd16(&lh[28]);
	uint64_t dataOff = (uint64_t)e.localHeaderOffset + 30 + nameLen + extraLen;

	std::vector<uint8_t> comp(e.compressedSize);
	if (e.compressedSize && !ReadRaw(dataOff, comp.data(), comp.size()))
		return false;

	if (e.method == 0 && e.compressedSize == e.uncompressedSize) {
		out.swap(comp);
	} else if (e.method == 8) {
#if defined(BR_HAVE_ZLIB)
		out.resize(e.uncompressedSize);
		z_stream zs;
		memset(&zs, 0, sizeof(zs));
		if (inflateInit2(&zs, -MAX_WBITS) != Z_OK)
			return false;
		zs.next_in = comp.data();
		zs.avail_in = (uInt)comp.size();
		zs.next_out = out.data();
		zs.avail_out = (uInt)out.size();
		int rc = inflate(&zs, Z_FINISH);
		inflateEnd(&zs);
		if (rc != Z_STREAM_END || zs.total_out != e.uncompressedSize)
			return false;
#else
		BRLOG("%s: deflate member needs zlib, which is not linked in this build",
		      e.name.c_str());
		return false;
#endif
	} else {
		return false; // unsupported method
	}

	if (out.size() && e.crc32) {
#if defined(BR_HAVE_ZLIB)
		uint32_t c = (uint32_t)crc32(0, out.data(), (uInt)out.size());
		if (c != e.crc32)
			return false;
#else
		// No zlib: the CRC cannot be verified. Stored members still decompress
		// correctly, but a corrupt member would go unnoticed.
#endif
	}
	return true;
}

bool ZipArchive::ReadByName(const char *name, std::vector<uint8_t> &out)
{
	const ZipEntry *e = Find(name);
	return e && Read(*e, out);
}

} // namespace br
