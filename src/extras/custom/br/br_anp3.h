// BR ANP3 layout. Views borrow the input until the engine copies the keys.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace br {

struct Anp3Sequence {
	char name[25];
	int16_t boneId;
	uint32_t frameCount;
	bool translated;
	const uint8_t *frames;
	size_t Stride() const { return translated ? 16 : 10; }
};

struct Anp3Animation {
	char name[25];
	std::vector<Anp3Sequence> sequences;
};

struct Anp3File {
	char block[25];
	std::vector<Anp3Animation> animations;
	size_t rotationSequences = 0, translationSequences = 0, keyframes = 0, consumed = 0;
};

// A type-3 track can leave the next header only two-byte aligned.
inline uint32_t Anp3U32(const uint8_t *p)
{
	return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

inline int16_t Anp3I16(const uint8_t *p)
{
	const int v = p[0] | (p[1] << 8);
	return int16_t(v < 0x8000 ? v : v - 0x10000);
}

inline void Anp3Name(char (&dst)[25], const uint8_t *src)
{
	size_t n = 0;
	while (n < 24 && src[n]) ++n;
	memcpy(dst, src, n);
	dst[n] = '\0';
}

// Validate the entire block before changing any animation manager state.
inline bool ParseAnp3(const uint8_t *data, size_t size, size_t maxAnims, Anp3File &out)
{
	const size_t header = 36;
	if (!data || size < header || memcmp(data, "ANP3", 4) != 0)
		return false;
	const uint32_t count = Anp3U32(data + 28), dataSize = Anp3U32(data + 32);
	if (dataSize < header - 8 || dataSize > size - 8 || !count || count > maxAnims)
		return false;
	const size_t end = size_t(dataSize) + 8;
	if (count > (end - header) / header)
		return false;
	Anp3File file = {};
	Anp3Name(file.block, data + 4);
	if (!file.block[0]) return false;
	file.animations.resize(count);
	size_t pos = header;
	for (auto &anim : file.animations) {
		if (end - pos < header) return false;
		Anp3Name(anim.name, data + pos);
		const uint32_t tracks = Anp3U32(data + pos + 24);
		size_t keysLeft = Anp3U32(data + pos + 28);
		pos += header; // +32 is flags, not a length
		if (!anim.name[0] || tracks > INT16_MAX || tracks > (end - pos) / header ||
		    keysLeft > end - pos - tracks * header)
			return false;
		anim.sequences.resize(tracks);
		for (auto &seq : anim.sequences) {
			// All track headers and the key byte budget were checked above.
			Anp3Name(seq.name, data + pos);
			const uint32_t type = Anp3U32(data + pos + 24);
			seq.frameCount = Anp3U32(data + pos + 28);
			const uint32_t tag = Anp3U32(data + pos + 32);
			pos += header;
			if ((type != 3 && type != 4) || (tag > INT16_MAX && tag != UINT32_MAX))
				return false;
			seq.boneId = tag == UINT32_MAX ? -1 : int16_t(tag);
			seq.translated = type == 4;
			seq.frames = data + pos;
			const size_t stride = seq.Stride();
			if (seq.frameCount > keysLeft / stride || seq.frameCount > INT32_MAX / 32)
				return false;
			int last = 0;
			for (uint32_t k = 0; k < seq.frameCount; ++k) {
				const int tick = Anp3I16(seq.frames + k * stride + 8);
				if (tick < last) return false;
				last = tick;
			}
			// Repeating a multi-key track without a time span would never advance.
			if (seq.frameCount > 1 && last == Anp3I16(seq.frames + 8)) return false;
			pos += seq.frameCount * stride;
			keysLeft -= seq.frameCount * stride;
			file.keyframes += seq.frameCount;
			if (seq.translated) ++file.translationSequences;
			else ++file.rotationSequences;
		}
		if (keysLeft != 0) return false;
	}
	file.consumed = pos; // Additional blocks can have trailing bytes inside or after dataSize.
	out = std::move(file);
	return true;
}

} // namespace br
