#pragma once

#include "rwcore.h"
#include "br_config.h"

#if defined(BR_ASSETS) && defined(RW_GL3)

namespace br {

// Must be called on the RenderWare thread with the GLES context current.
RwTexture *LoadBtxAsTexture(const char *name);
void InstallTextureReader();
void RestoreTextureReader();
void DebugLoadFirstTexture();

// Reports how many BTX textures were uploaded and how many were missing.
void LogTextureStats();

// The native size of a .btx, in pixels. The BR artwork does not have one
// common shape (the round buttons are 256x256, the wide plates are 512x256,
// ...), so anything that draws it has to know the proportions to avoid
// squashing it. Returns false when the file is not there yet.
bool GetBtxSize(const char *name, int &width, int &height);

} // namespace br

#endif //BR_ASSETS && RW_GL3
