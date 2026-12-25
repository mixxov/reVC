// br_fs.cpp — see br_fs.h
#include "br_fs.h"

#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

namespace br {

#if defined(_WIN32)

bool ListDirectory(const std::string &dir,
                   std::vector<std::string> &files,
                   std::vector<std::string> &subdirs)
{
	WIN32_FIND_DATAA data;
	// The search pattern has to be built with the platform separator, and
	// FindFirstFile does not like a trailing backslash. The storage root
	// ends in a forward slash (it comes from STORAGE_ROOT), so the
	// separators have to be normalised first.
	std::string pattern = dir;
	for (size_t i = 0; i < pattern.size(); ++i)
		if (pattern[i] == '/')
			pattern[i] = '\\';
	while (!pattern.empty() && pattern[pattern.size() - 1] == '\\')
		pattern.erase(pattern.size() - 1);
	pattern += "\\*";

	HANDLE h = FindFirstFileA(pattern.c_str(), &data);
	if (h == INVALID_HANDLE_VALUE)
		return false;
	do {
		const char *name = data.cFileName;
		if (!strcmp(name, ".") || !strcmp(name, ".."))
			continue;
		if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
			subdirs.push_back(name);
		} else {
			files.push_back(name);
		}
	} while (FindNextFileA(h, &data));
	FindClose(h);
	return true;
}

bool IsRegularFile(const std::string &path)
{
	DWORD attrs = GetFileAttributesA(path.c_str());
	return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

#else

bool ListDirectory(const std::string &dir,
                   std::vector<std::string> &files,
                   std::vector<std::string> &subdirs)
{
	DIR *d = opendir(dir.c_str());
	if (!d)
		return false;
	struct dirent *de;
	while ((de = readdir(d)) != NULL) {
		std::string name = de->d_name;
		if (name == "." || name == "..")
			continue;
		std::string full = dir + "/" + name;
		struct stat st;
		if (stat(full.c_str(), &st) != 0)
			continue;
		if (S_ISDIR(st.st_mode))
			subdirs.push_back(name);
		else
			files.push_back(name);
	}
	closedir(d);
	return true;
}

bool IsRegularFile(const std::string &path)
{
	struct stat st;
	return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

#endif

} // namespace br
