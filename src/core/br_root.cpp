// br_root.cpp — see br_root.h
#include "br_root.h"

#include <cstdlib>
#include <cstring>
#include <string>

#if defined(ANDROID)
#include <sys/stat.h>
#endif

namespace br {

#if defined(ANDROID)

// The candidate roots, in the order they are tried.
//
//  1) the folder the launcher imported the cache into (the app-private
//     storage) -- that one comes first, it is the one the player chose;
//  2) the classic game folder on the memory card;
//  3) the folder the Black Russia launcher of the original game keeps its
//     cache in.
//
// The last one matters: the cache is 2.4 GB, and copying it into the
// app-private storage of this launcher is both slow and pointless when it
// is already on the card. The engine reads it there directly.
static const char *const kCandidates[] = {
	"/sdcard/Android/data/com.oldrussia.launcher/files",
	"/sdcard/Android/data/com.revc.game/files",
	"/sdcard/reVC",
	"/sdcard/files",
};

// A folder holds the cache when the archives of the city are in it, or when
// the data files of the cache are. Either one is enough: the cache of a
// player that has the models but not the sounds is still the cache.
static bool FolderHasCache(const std::string &root)
{
#if defined(ANDROID)
	static const char *const kMarkers[] = {
		"/mesh",
		"/data/config.dat",
		"/data/GTA_VC.DAT",
	};
	for (const char *marker : kMarkers) {
		std::string path = root + marker;
		struct stat info;
		if (stat(path.c_str(), &info) != 0)
			continue;
		if (S_ISDIR(info.st_mode) || S_ISREG(info.st_mode))
			return true;
	}
#else
	(void)root;
#endif
	return false;
}

#endif // defined(ANDROID)

static std::string g_cacheRoot;

const char *RefreshCacheRoot()
{
	g_cacheRoot.clear();

	// The launcher passes the folder it imported the cache into through
	// STORAGE_ROOT (the --dir switch of the engine). That one comes first.
	if (const char *root = getenv("STORAGE_ROOT")) {
		if (root && *root) {
			std::string candidate(root);
			// A trailing slash would double up in the paths that are built
			// out of it.
			while (candidate.size() > 1 && candidate.back() == '/')
				candidate.pop_back();
			// The launcher imports the cache into the app-private storage,
			// and that is the only place the game can read it from on a
			// phone that keeps the files of other apps to itself. So the
			// folder the launcher points at is taken as it is.
			g_cacheRoot = candidate;
			return g_cacheRoot.c_str();
		}
	}

#if defined(ANDROID)
	// The folders on the memory card are a fallback for the case that the
	// game is started without the launcher, and for the older phones that
	// let an app read the card as it pleases. On the newer ones the read
	// is refused and the folders are simply not there.
	for (const char *candidate : kCandidates) {
		if (!FolderHasCache(candidate))
			continue;
		g_cacheRoot = candidate;
		return g_cacheRoot.c_str();
	}
#endif

	return g_cacheRoot.c_str();
}

const char *FindCacheRoot()
{
	if (g_cacheRoot.empty())
		RefreshCacheRoot();
	return g_cacheRoot.c_str();
}

} // namespace br
