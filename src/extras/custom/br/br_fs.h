// br_fs.h — portable directory listing for the Black Russia asset loader.
//
// The catalog has to walk the cache directory looking for .bpc/.zip
// containers. The Android build used <dirent.h>, which does not exist in
// MSVC, so the platform split lives here: Win32 uses FindFirstFile/FindNextFile,
// everything else keeps the POSIX opendir/readdir path.
#pragma once

#include <string>
#include <vector>

namespace br {

// Lists the names (not full paths) of the regular files in `dir`.
// Directories are reported separately in `subdirs` so the caller can recurse.
bool ListDirectory(const std::string &dir,
                   std::vector<std::string> &files,
                   std::vector<std::string> &subdirs);

// True when `path` exists and is a regular file.
bool IsRegularFile(const std::string &path);

} // namespace br
