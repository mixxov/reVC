// br_selftest.cpp — offline smoke test for the Black Russia asset loader.
//
// Exercises the three format layers the loader implements, against real files
// from a BR cache:
//
//   1) .bpc  — ZIP container            (br_zip.cpp)
//   2) .mod  — TEA-encrypted RW model   (br_mod.cpp)
//   3) .btx  — KTX1 texture             (br_btx.h)
//
// It is a development tool: nothing links it into the game build. Compile it
// standalone against the BR module:
//
//   clang++ -std=c++11 -DBR_HAVE_ZLIB -DBR_SELFTEST_STANDALONE \
//           br_selftest.cpp br_zip.cpp br_mod.cpp br_catalog.cpp br_fs.cpp \
//           -lz -o br_selftest
//
//   Usage: br_selftest <cache-root> [ipl-file ...]
//   e.g.   br_selftest /sdcard/files data/maps/8bit/beach.IPL
//
// The engine-independent layers (zip/mod/btx) are the ones covered here; the
// RenderWare bridge needs a live engine and is covered by the in-game
// DebugLoadModelAfterRw() probe.
//
// BR_SELFTEST_STANDALONE guards the whole file. The game build compiles
// every .cpp under src/ (both CMake and premake glob the tree), and a second
// main() in the executable would be a duplicate-symbol link error on Windows.
// Without the define the translation unit is empty, which is exactly what the
// game build wants.

#if defined(BR_SELFTEST_STANDALONE)

#include "br_btx.h"
#include "br_catalog.h"
#include "br_mod.h"
#include "br_zip.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

void Check(bool ok, const char *what, const char *detail = nullptr)
{
	++g_checks;
	printf("[%s] %s%s%s\n", ok ? " OK " : "FAIL", what,
	       detail ? " -- " : "", detail ? detail : "");
	if (!ok)
		++g_failures;
}

// --- 1) .bpc container ---------------------------------------------------

void TestArchive(br::ZipArchive &zip, const char *path)
{
	printf("\n== archive: %s (%d members) ==\n", path, (int)zip.Entries().size());
	if (zip.Entries().empty()) {
		Check(false, "archive has members");
		return;
	}
	for (size_t i = 0; i < zip.Entries().size() && i < 5; ++i) {
		const br::ZipEntry &e = zip.Entries()[i];
		printf("     - %s (%u -> %u bytes, method %u)\n", e.name.c_str(),
		       e.compressedSize, e.uncompressedSize, e.method);
	}

	// Extract the first member. ZipArchive verifies the CRC32 while reading.
	const br::ZipEntry &e = zip.Entries()[0];
	// A name ending in '/' is a directory marker: it legitimately has no
	// payload, so only real files are checked for content.
	const bool isDir = !e.name.empty() && e.name[e.name.size() - 1] == '/';
	std::vector<uint8_t> out;
	if (!zip.Read(e, out)) {
		Check(false, "read member (CRC verified)", e.name.c_str());
		return;
	}
	Check(out.size() == e.uncompressedSize, "member size matches central directory",
	      e.name.c_str());
	if (isDir)
		Check(out.empty(), "directory entry has no payload", e.name.c_str());
	else
		Check(!out.empty(), "member has payload", e.name.c_str());
}

// --- 2) .mod model -------------------------------------------------------

void TestMod(const char *name, const std::vector<uint8_t> &raw)
{
	printf("\n== model: %s (%u bytes) ==\n", name, (unsigned)raw.size());
	if (!br::IsBrMod(raw.data(), raw.size())) {
		Check(false, "BR magic present", name);
		return;
	}
	Check(true, "BR magic present", name);

	int variant = -1;
	std::vector<uint8_t> rw;
	if (!br::DecryptMod(raw.data(), raw.size(), rw, &variant)) {
		Check(false, "decrypt", name);
		return;
	}
	Check(!rw.empty(), "decrypted payload is non-empty", name);
	Check(variant >= 0, "key variant detected", name);
	printf("     variant=%d, rw=%u bytes\n", variant, (unsigned)rw.size());

	const bool looksRW = br::LooksLikeRwStream(rw.data(), rw.size());
	Check(looksRW, "decrypted stream looks like RenderWare", name);
	if (looksRW)
		br::DumpChunkTree(rw.data(), rw.size(), 2);
}

// --- 3) .btx texture -----------------------------------------------------

void TestBtx(const char *name, const std::vector<uint8_t> &raw)
{
	printf("\n== texture: %s (%u bytes) ==\n", name, (unsigned)raw.size());
	br::BtxInfo info;
	if (!br::ParseBtxHeader(raw.data(), raw.size(), &info)) {
		Check(false, "parse BTX header", name);
		return;
	}
	Check(true, "parse BTX header", name);
	printf("     %ux%u, %u mip levels, glInternalFormat=0x%x\n",
	       info.width, info.height, info.mipLevels, info.glInternalFormat);
	Check(info.width > 0 && info.height > 0, "texture has dimensions", name);
	Check(info.mipLevels > 0 && info.mipLevels <= 15, "mip level count is sane", name);
}

bool EndsWith(const std::string &s, const char *suffix)
{
	const size_t n = strlen(suffix);
	return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

// --- 4) BR world: IPL placements -> .mod members -------------------------
//
// The map loader (CFileLoader::LoadBrWorld / StreamBrWorld) reads IPL files
// of the form
//
//     inst
//     <id>, <model>, <area>, <x>, <y>, <z>, <qx>, <qy>, <qz>, <qw>, <lod>
//     end
//
// and resolves every placement to the member "<model>.mod" in the BR cache.
// This test replays that resolution offline: it parses the IPL text and asks
// the catalog whether the matching .mod exists. It cannot build the world
// (that needs the live engine), but it proves the format assumptions and the
// naming convention, which are the parts that are easy to get wrong.

void TestIpl(const char *path, br::Catalog &cat, int &placements, int &resolved,
             bool &haveTerrain, float &terrainX, float &terrainY, float &terrainZ)
{
	FILE *f = fopen(path, "rb");
	if (!f) {
		Check(false, "open IPL", path);
		return;
	}
	char line[512];
	bool inInst = false;
	int total = 0, hits = 0;
	while (fgets(line, sizeof(line), f)) {
		// The engine's LoadLine() replaces commas with spaces before parsing.
		for (char *p = line; *p; ++p) {
			if (*p == ',')
				*p = ' ';
			else if (*p == '\r' || *p == '\n')
				*p = '\0';
		}
		char *s = line;
		while (*s == ' ' || *s == '\t')
			++s;
		if (*s == '\0' || *s == '#')
			continue;
		if (!strncmp(s, "inst", 4)) {
			inInst = true;
			continue;
		}
		if (!strncmp(s, "end", 3)) {
			inInst = false;
			continue;
		}
		if (!inInst)
			continue;

		int id = 0, area = 0, lod = 0;
		char model[32] = "";
		float x = 0, y = 0, z = 0, qx = 0, qy = 0, qz = 0, qw = 0;
		if (sscanf(s, "%d %31s %d %f %f %f %f %f %f %f %d", &id, model, &area,
		           &x, &y, &z, &qx, &qy, &qz, &qw, &lod) != 11)
			continue;
		++total;

		// Same bounds the map loader applies before accepting a placement.
		if (!(fabsf(x) < 4000 && fabsf(y) < 4000 && fabsf(z) < 10000))
			continue;
		float qlen2 = qx * qx + qy * qy + qz * qz + qw * qw;
		if (!(qlen2 > 0.5f && qlen2 < 1.5f))
			continue;

		// The map loader looks the mesh up as "<model>.mod".
		char member[64];
		snprintf(member, sizeof(member), "%s.mod", model);
		if (cat.Find(member))
			++hits;

		if (!haveTerrain && !strcmp(model, "Arz_terN_185")) {
			// The tile the player starts on. The world loader takes its
			// placement as the spawn point, so it has to be present and
			// its position has to survive the bounds check.
			haveTerrain = true;
			terrainX = x;
			terrainY = y;
			terrainZ = z;
		}
	}
	fclose(f);

	printf("     %s: %d placements, %d resolve to a .mod\n", path, total, hits);
	if (haveTerrain)
		printf("     terrain tile Arz_terN_185 at %.1f %.1f %.1f\n", terrainX, terrainY, terrainZ);
	placements += total;
	resolved += hits;
	Check(total > 0, "IPL contains placements", path);
}

} // namespace

int main(int argc, char **argv)
{
	if (argc < 2) {
		printf("usage: %s <cache-root>\n", argv[0]);
		return 2;
	}

	const char *root = argv[1];
	br::Catalog &cat = br::GetCatalog();
	const int archives = cat.Init(root);
	printf("catalog: %d archives, %d members\n", archives, cat.MemberCount());
	if (archives == 0) {
		printf("no archives under %s\n", root);
		return 1;
	}
	cat.DumpStats();

	// 1) every archive opens and its first member extracts cleanly.
	for (int i = 0; i < cat.ArchiveCount(); ++i) {
		br::ZipArchive *zip = const_cast<br::ZipArchive *>(cat.ArchiveAt(i));
		if (zip)
			TestArchive(*zip, zip->Entries().empty() ? "?" : zip->Entries()[0].name.c_str());
	}

	// 2) probe the members: find the first .mod and the first .btx and
	//    validate them.
	std::vector<std::string> names;
	cat.CollectMemberNames(names);
	printf("\n== probing %d members ==\n", (int)names.size());

	bool haveMod = false, haveBtx = false;
	int probed = 0;
	for (const std::string &name : names) {
		if (haveMod && haveBtx)
			break;
		const bool isMod = !haveMod && EndsWith(name, ".mod");
		const bool isBtx = !haveBtx && EndsWith(name, ".btx");
		if (!isMod && !isBtx)
			continue;
		std::vector<uint8_t> raw;
		if (!cat.Read(name.c_str(), raw)) {
			Check(false, "catalog read", name.c_str());
			continue;
		}
		++probed;
		if (isMod) {
			haveMod = true;
			TestMod(name.c_str(), raw);
		} else {
			haveBtx = true;
			TestBtx(name.c_str(), raw);
		}
	}
	Check(probed > 0, "found at least one .mod or .btx member to probe");

	// 3) if an IPL directory was given, replay the BR world resolution.
	if (argc >= 3) {
		printf("\n== BR world: IPL -> .mod resolution ==\n");
		int placements = 0, resolved = 0;
		bool haveTerrain = false;
		float terrainX = 0, terrainY = 0, terrainZ = 0;
		for (int i = 3; i < argc; ++i)
			TestIpl(argv[i], cat, placements, resolved,
			        haveTerrain, terrainX, terrainY, terrainZ);
		printf("     total: %d placements, %d resolve to a .mod (%.1f%%)\n",
		       placements, resolved,
		       placements ? 100.0 * resolved / placements : 0.0);
		Check(placements > 0, "IPL files contain placements");
		Check(resolved > 0, "at least one IPL placement resolves to a .mod member");
		if (haveTerrain)
			printf("     spawn tile Arz_terN_185 at %.1f %.1f %.1f\n",
			       terrainX, terrainY, terrainZ);
		else
			Check(false, "a terrain tile placement was found");
	}

	printf("\n%s — %d checks, %d failure(s)\n", g_failures ? "FAILED" : "PASSED",
	       g_checks, g_failures);
	return g_failures ? 1 : 0;
}

#endif // BR_SELFTEST_STANDALONE
