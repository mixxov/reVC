#ifndef __GTA_BR_ROOT_H__
#define __GTA_BR_ROOT_H__

// br_root.h — where the Black Russia cache lives.
//
// The cache of Black Russia is the whole game: the models of the city come
// out of the .bpc archives in the mesh folder, the textures out of the ones
// in the textures folder, and the data files (the placement lists, the
// objects, the handling) are ordinary files in the data folder.
//
// The launcher imports the cache into the app-private storage, but a player
// who already has the cache on the memory card keeps it there, and the
// engine has to find it on its own then. So both the file manager and the
// catalogue of the cache ask this module where the cache is, and get the
// same answer: one place, one cache, no guessing.
//
// The answer is a path that holds the cache folder, without a trailing
// slash, or an empty string when there is no cache at all.

namespace br {

// The folder that holds the cache, or an empty string when there is none.
// The search is done once and remembered.
const char *FindCacheRoot();

// The same, but the search is done again. Used when the launcher has
// imported the cache after the engine was already started.
const char *RefreshCacheRoot();

} // namespace br

#endif // __GTA_BR_ROOT_H__
