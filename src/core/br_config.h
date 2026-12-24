// br_config.h — compile-time switches for the Black Russia asset layer.
//
// The BR content (world, models, textures) is not Android-only: it is the
// whole point of this fork. What differs per platform is only the amount of
// content and the sector grid, so the feature switch lives here instead of
// being spelled "#ifdef ANDROID" at every call site.
//
// BR_ASSETS is 1 when the engine should load the Black Russia cache:
//
//   Android  — always on, the launcher ships the .bpc cache;
//   desktop — on, but the cache is optional: when no .bpc container is found
//             the loader simply finds nothing and the game runs as plain VC.
//
// Define BR_ASSETS=0 explicitly to build without the BR layer at all.
#ifndef __GTA_BR_CONFIG_H__
#define __GTA_BR_CONFIG_H__

#ifndef BR_ASSETS
	#define BR_ASSETS 1
#endif

// BR_ASSETS_WIDE_WORLD — the BR world spans roughly -4000..+4000 on both
// axes, which does not fit the original 80x80 sector grid (4000x4000 units
// of 50 units each). The wide grid is 160x160 sectors starting at -4000.
//
// The wide grid is used on every platform, not just Android: the IPL
// placements of the BR map reach past -2400, and the loader drops any
// placement whose bounding box leaves the grid (see the WORLD_MIN_X check
// in CFileLoader::StreamBrWorld). On the original grid the city would
// simply be empty outside the middle of the map.
//
// The grid size is not a world border in the original engine either — the
// native 50-unit cells are kept, only the number of cells grows.
#ifndef BR_ASSETS_WIDE_WORLD
	#if BR_ASSETS
		#define BR_ASSETS_WIDE_WORLD 1
	#else
		#define BR_ASSETS_WIDE_WORLD 0
	#endif
#endif

#endif // __GTA_BR_CONFIG_H__
