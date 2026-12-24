// br_catalog.cpp — see br_catalog.h
#include "br_catalog.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "br_fs.h"
#include "br_log.h"
#include "br_mod.h"

namespace br {

static Catalog g_catalog;

Catalog &GetCatalog() { return g_catalog; }

static bool EndsWith(const std::string &s, const char *suffix)
{
	size_t n = strlen(suffix);
	return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

static void AddDir(std::vector<std::unique_ptr<ZipArchive>> &out,
                   const std::string &dir, bool recursive)
{
	std::vector<std::string> files, subdirs;
	if (!ListDirectory(dir, files, subdirs))
		return;
	for (const std::string &name : files) {
		bool isArchive = EndsWith(name, ".bpc") || EndsWith(name, ".zip");
		if (!isArchive)
			continue;
		std::string full = dir + "/" + name;
		std::unique_ptr<ZipArchive> z(new ZipArchive());
		if (z->Open(full.c_str())) {
			BRLOG("opened %s (%d members)", full.c_str(), (int)z->Entries().size());
			out.push_back(std::move(z));
		}
	}
	if (!recursive)
		return;
	for (const std::string &name : subdirs)
		AddDir(out, dir + "/" + name, recursive);
}

int Catalog::Init(const char *root)
{
	m_archives.clear();
	if (!root)
		return 0;
	std::string base(root);

	// Order matters: mesh first (models), then textures, then audio/gui.
	AddDir(m_archives, base + "/mesh", false);
	AddDir(m_archives, base + "/textures", false);
	AddDir(m_archives, base + "/audio", true);
	// Include root archives (common.zip, gui.bpc) even with mesh present.
	// Only recurse here when none of the standard folders yielded archives.
	AddDir(m_archives, base, m_archives.empty());

	return (int)m_archives.size();
}

int Catalog::MemberCount() const
{
	int n = 0;
	for (auto &a : m_archives)
		n += (int)a->Entries().size();
	return n;
}

const ZipArchive *Catalog::ArchiveAt(int index) const
{
	if (index < 0 || index >= (int)m_archives.size())
		return nullptr;
	return m_archives[index].get();
}

void Catalog::CollectMemberNames(std::vector<std::string> &out) const
{
	for (auto &a : m_archives)
		for (auto &e : a->Entries())
			out.push_back(e.name);
}

const ZipEntry *Catalog::Find(const char *name) const
{
	for (auto &a : m_archives) {
		const ZipEntry *e = a->Find(name);
		if (e)
			return e;
	}
	return nullptr;
}

bool Catalog::Read(const char *name, std::vector<uint8_t> &out)
{
	for (auto &a : m_archives) {
		const ZipEntry *e = a->Find(name);
		if (e && a->Read(*e, out))
			return true;
	}
	return false;
}

void Catalog::DumpStats() const
{
	BRLOG("catalog: %d archives, %d members", ArchiveCount(), MemberCount());
}

bool Catalog::SelfTestArrow()
{
	std::vector<uint8_t> raw;
	if (!Read("arrow.mod", raw)) {
		BRLOG("selftest: arrow.mod not found");
		return false;
	}
	std::vector<uint8_t> rw;
	int variant = -1;
	if (!DecryptMod(raw.data(), raw.size(), rw, &variant)) {
		BRLOG("selftest: DecryptMod failed");
		return false;
	}
	bool ok = LooksLikeRwStream(rw.data(), rw.size());
	BRLOG("selftest arrow.mod: variant=%d, rw=%d bytes, looksRW=%d", variant, (int)rw.size(), ok ? 1 : 0);
	if (ok)
		DumpChunkTree(rw.data(), rw.size(), 3);
	return ok;
}

bool InitFromStorage()
{
	Catalog &cat = GetCatalog();

	// Candidate roots, in priority order:
	//  1) STORAGE_ROOT — set by --dir (launcher) or REVC.setGamePath (JNI);
	//  2) the classic VC game folder on external storage;
	//  3) the app-private files dir, where the BR cache usually lives.
	// The launcher does not always pass --dir, so the fallbacks matter: without
	// them the loader would silently find nothing and every .mod lookup fails.
	static const char *const kFallbackRoots[] = {
		"/sdcard/reVC",
		"/sdcard/Android/data/com.revc.game/files",
		"/sdcard/files",
	};
	int n = 0;
	if (const char *root = getenv("STORAGE_ROOT")) {
		if (root && *root)
			n = cat.Init(root);
	}
	for (const char *fallback : kFallbackRoots) {
		if (n > 0)
			break;
		n = cat.Init(fallback);
	}
#if !defined(ANDROID)
	// Desktop: the game folder is the working directory, and the cache may
	// also sit next to the executable (a portable install). Try both, but
	// only when nothing was found yet.
	if (n == 0) {
		n = cat.Init(".");
		if (n == 0)
			n = cat.Init("..");
	}
#endif
	if (n == 0) {
		BRLOG("no .bpc archives found (STORAGE_ROOT=%s, fallbacks tried)",
		      getenv("STORAGE_ROOT") ? getenv("STORAGE_ROOT") : "(unset)");
		return false;
	}
	cat.DumpStats();
	cat.SelfTestArrow();
	return true;
}

} // namespace br
