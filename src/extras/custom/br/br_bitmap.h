// Decode BR .btx textures into plain ARGB pixels (no GL context needed).
//
// The Android launcher uses this to draw the Black Russia HUD artwork
// (hud2_* buttons, bars, weapon icons) directly from the installed
// br_tex_mobile.astc.bpc - nothing is pre-converted to PNG.
#pragma once

#include <cstdint>
#include <vector>

namespace br {

// Returns false when the texture is missing or stored in a block-compressed
// format (ASTC/ETC1) that cannot be decoded without a GPU.
bool DecodeBtxArgb(const char *name, int *width, int *height,
                   std::vector<uint32_t> &pixels);

} // namespace br
