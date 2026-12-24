// br_zip.h — минимальный ZIP-ридер для Black Russia .bpc-контейнеров.
//
// .bpc — обычный ZIP (deflate/stored). Исключение: common.bpc/common.zip
// обёрнут позиционным XOR (20-байтный ключ, byte[i] ^= key[i % 20]); ключ
// НЕ хранится в репозитории — берётся из env BR_COMMON_KEY или из файла
// <storage>/br_common.key.
//
// Deflate разжимается системным zlib (Android: libz).
#pragma once

#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace br {

struct ZipEntry {
	std::string name;
	uint32_t localHeaderOffset = 0;
	uint32_t compressedSize = 0;
	uint32_t uncompressedSize = 0;
	uint32_t crc32 = 0;
	uint16_t method = 0;      // 0 = stored, 8 = deflate
};

class ZipArchive {
public:
	ZipArchive() = default;
	~ZipArchive();

	bool Open(const char *path);
	void Close();

	// Match the full file name, case-insensitively.
	const ZipEntry *Find(const char *name) const;

	// Extract a member into `out`. Verifies CRC32.
	bool Read(const ZipEntry &e, std::vector<uint8_t> &out);
	bool ReadByName(const char *name, std::vector<uint8_t> &out);

	const std::vector<ZipEntry> &Entries() const { return m_entries; }
	bool IsOpen() const { return m_file != nullptr; }

private:
	bool ReadRaw(uint64_t off, void *dst, size_t n);
	bool ParseCentralDirectory();

	FILE *m_file = nullptr;
	bool m_wrapped = false;          // true => apply positional XOR
	std::vector<uint8_t> m_key;      // 20 bytes from env / key file
	std::vector<ZipEntry> m_entries;
	std::map<std::string, size_t> m_byName;
};

// Fold ASCII case but preserve the file type.
std::string ZipNormalizeName(const char *name);

} // namespace br
