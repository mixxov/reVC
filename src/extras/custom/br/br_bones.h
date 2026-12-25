// br_bones.h — the bones of the Black Russia models, in the numbering of the
// original game.
#pragma once

namespace br {

// The bones of the cache are named after the anatomy, while the engine looks
// them up by the numbers of the original game. The names of the bones of a
// model are translated with the same numbers that the names of the
// animations of the cache carry.
//
// The name of a bone is the name of the frame of the model it belongs to.
// The name of a frame is the name of the frame of the model, or the name of
// the bone of the skeleton it belongs to.
int BoneTagFromName(const char *name);

} // namespace br
