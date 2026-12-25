// br_anim.cpp — see br_anim.h
#include "br_anim.h"

#include "common.h"
#include "AnimManager.h"
#include "AnimBlendHierarchy.h"
#include "AnimBlendSequence.h"
#include "br_anp3.h"
#include "br_catalog.h"
#include "br_log.h"

namespace br {

// Сколько анимаций движок может держать одновременно: ms_aAnimations имеет
// NUMANIMATIONS элементов. BR-кеш содержит больше тысячи анимаций, поэтому
// пул расширяется через BR_ASSETS (см. config.h).
static const int MAX_ANIMS_PER_FILE = 512;

// Заполняет одну последовательность движка из дорожки ANP3.
//
// Формат кадра совпадает с KeyFrameCompressed движка:
//   rotation    — 4 x int16, деление на 4096;
//   translation — 3 x int16, деление на 1024 (только у дорожек типа 4);
//   time        — int16, деление на 60 (абсолютное время кадра).
static bool FillSequence(CAnimBlendSequence &seq, const Anp3Sequence &src)
{
	if(src.frameCount == 0 || src.frameCount > 0xFFFF)
		return false;
	seq.SetName((char *)src.name);
	seq.SetNumFrames((int)src.frameCount, src.translated, true);
	seq.SetBoneTag(src.boneId);

	const uint8_t *frames = src.frames;
	const size_t stride = src.Stride();
	if(src.translated){
		KeyFrameTransCompressed *kf = (KeyFrameTransCompressed *)seq.GetKeyFrameCompressed(0);
		for(uint32_t k = 0; k < src.frameCount; ++k, ++kf){
			const int16_t *v = (const int16_t *)(frames + k * stride);
			kf->rot[0] = v[0];
			kf->rot[1] = v[1];
			kf->rot[2] = v[2];
			kf->rot[3] = v[3];
			kf->trans[0] = v[4];
			kf->trans[1] = v[5];
			kf->trans[2] = v[6];
			kf->deltaTime = v[7];
		}
	}else{
		KeyFrameCompressed *kf = (KeyFrameCompressed *)seq.GetKeyFrameCompressed(0);
		for(uint32_t k = 0; k < src.frameCount; ++k, ++kf){
			const int16_t *v = (const int16_t *)(frames + k * stride);
			kf->rot[0] = v[0];
			kf->rot[1] = v[1];
			kf->rot[2] = v[2];
			kf->rot[3] = v[3];
			kf->deltaTime = v[4];
		}
	}
	return true;
}

bool LoadBrAnimationFile(const char *name)
{
	std::vector<uint8_t> raw;
	if(!GetCatalog().Read(name, raw)){
		BRLOG("animation %s not found in catalog", name);
		return false;
	}
	Anp3File file;
	if(!ParseAnp3(raw.data(), raw.size(), MAX_ANIMS_PER_FILE, file)){
		BRLOG("animation %s: not a valid ANP3 block", name);
		return false;
	}
	if(file.animations.empty())
		return false;

	// Регистрируем блок анимаций. Имена блоков в BR совпадают с GTA3
	// ("ped", "van", "bikes", ...), поэтому ассоциации движка находят их.
	const int blockIndex = CAnimManager::RegisterAnimBlockChecked(file.block);
	if(blockIndex < 0){
		BRLOG("animation %s: no room for block %s", name, file.block);
		return false;
	}

	// Сколько иерархий нужно: по одной на анимацию в файле.
	const int32 first = CAnimManager::AllocateAnimations((int32)file.animations.size());
	if(first < 0){
		BRLOG("animation %s: animation pool is full", name);
		return false;
	}

	size_t tracks = 0;
	for(size_t a = 0; a < file.animations.size(); ++a){
		const Anp3Animation &src = file.animations[a];
		CAnimBlendHierarchy *hier = CAnimManager::GetAnimationByIndex(first + (int32)a);
		hier->Shutdown();
		hier->SetName((char *)src.name);
		hier->sequences = new CAnimBlendSequence[src.sequences.size()];
		hier->numSequences = (int16)src.sequences.size();
		hier->compressed = true;
		hier->keepCompressed = false;
		for(size_t s = 0; s < src.sequences.size(); ++s){
			if(!FillSequence(hier->sequences[s], src.sequences[s])){
				BRLOG("animation %s: bad track %s", name, src.sequences[s].name);
				continue;
			}
			++tracks;
		}
		// Длительность считается по сжатым кадрам: движок распакует их
		// позже, но totalLength нужен уже сейчас.
		hier->CalcTotalTimeCompressed();
	}

	CAnimManager::SetAnimationBlockInfo(blockIndex, first, (int32)file.animations.size());
	BRLOG("animation %s: block %s, %d anims, %d tracks",
	      name, file.block, (int)file.animations.size(), (int)tracks);
	return true;
}

int LoadBrAnimations()
{
	// Список .ani лежит в br_anim.bpc; имена членов архива доступны через
	// каталог.
	std::vector<std::string> members;
	GetCatalog().CollectMemberNames(members);

	int loaded = 0;
	int skipped = 0;
	for(const std::string &member : members){
		if(member.size() < 4)
			continue;
		if(member.compare(member.size() - 4, 4, ".ani") != 0)
			continue;
		std::string stem = member.substr(0, member.size() - 4);
		if(LoadBrAnimationFile(stem.c_str()))
			++loaded;
		else
			++skipped;
	}
	BRLOG("loaded %d BR animation files (%d skipped)", loaded, skipped);
	return loaded;
}

} // namespace br
