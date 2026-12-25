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
// Формат кадра (проверено по всему кэшу br_anim.bpc):
//   type 3 — 4 x int16 кватернион (деление на 4096) + int16 время (деление на 60);
//   type 4 — те же 4 x int16 кватернион, затем int16 время (деление на 60)
//             и 3 x int16 трансляция (деление на 1024).
// Время во всех дорожках лежит по смещению 8 и не убывает.
//
// Движок собран без ANIM_COMPRESSION, поэтому он читает только несжатые
// кадры (keyFrames); сжатые (keyFramesCompressed) он не трогает.
static bool FillSequence(CAnimBlendSequence &seq, const Anp3Sequence &src)
{
	if(src.frameCount == 0 || src.frameCount > 0xFFFF)
		return false;
	seq.SetName((char *)src.name);
	seq.SetNumFrames((int)src.frameCount, src.translated, false);
	seq.SetBoneTag(src.boneId);

	const uint8_t *frames = src.frames;
	const size_t stride = src.Stride();
	const float rotScale = 1.0f/4096.0f;
	const float timeScale = 1.0f/60.0f;
	const float transScale = 1.0f/1024.0f;
	if(src.translated){
		KeyFrameTrans *kf = (KeyFrameTrans *)seq.GetKeyFrame(0);
		for(uint32_t k = 0; k < src.frameCount; ++k, ++kf){
			const int16_t *v = (const int16_t *)(frames + k * stride);
			kf->rotation.x = v[0]*rotScale;
			kf->rotation.y = v[1]*rotScale;
			kf->rotation.z = v[2]*rotScale;
			kf->rotation.w = v[3]*rotScale;
			kf->deltaTime = v[4]*timeScale;
			kf->translation.x = v[5]*transScale;
			kf->translation.y = v[6]*transScale;
			kf->translation.z = v[7]*transScale;
		}
	}else{
		KeyFrame *kf = (KeyFrame *)seq.GetKeyFrame(0);
		for(uint32_t k = 0; k < src.frameCount; ++k, ++kf){
			const int16_t *v = (const int16_t *)(frames + k * stride);
			kf->rotation.x = v[0]*rotScale;
			kf->rotation.y = v[1]*rotScale;
			kf->rotation.z = v[2]*rotScale;
			kf->rotation.w = v[3]*rotScale;
			kf->deltaTime = v[4]*timeScale;
		}
	}
	return true;
}

bool LoadBrAnimationFile(const char *name)
{
	std::vector<uint8_t> raw;
	bool found = GetCatalog().Read(name, raw);
	if(!found){
		// Некоторые архивы хранят член без расширения - пробуем и такой
		// вариант, прежде чем считать файл потерянным.
		std::string stem(name);
		if(stem.size() > 4 && stem.compare(stem.size() - 4, 4, ".ani") == 0){
			stem.resize(stem.size() - 4);
			found = GetCatalog().Read(stem.c_str(), raw);
		}
	}
	if(!found){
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

	// Один блок может лежать в нескольких файлах (SM_MelnRot_A): тогда
	// анимации дописываются в конец уже загруженных.
	int32 first = 0;
	const int32 already = CAnimManager::GetAnimationBlockNumAnims(blockIndex);
	if(already > 0){
		first = CAnimManager::AllocateAnimations((int32)file.animations.size());
		if(first < 0){
			BRLOG("animation %s: animation pool is full", name);
			return false;
		}
		first = CAnimManager::GetAnimationBlockFirstIndex(blockIndex) + already;
		CAnimManager::SetAnimationBlockInfo(blockIndex, first - already, already + (int32)file.animations.size());
	}else{
		first = CAnimManager::AllocateAnimations((int32)file.animations.size());
		if(first < 0){
			BRLOG("animation %s: animation pool is full", name);
			return false;
		}
	}

	size_t tracks = 0;
	for(size_t a = 0; a < file.animations.size(); ++a){
		const Anp3Animation &src = file.animations[a];
		CAnimBlendHierarchy *hier = CAnimManager::GetAnimationByIndex(first + (int32)a);
		hier->Shutdown();
		hier->SetName((char *)src.name);
		hier->sequences = new CAnimBlendSequence[src.sequences.size()];
		hier->numSequences = (int16)src.sequences.size();
		hier->compressed = false;
		hier->keepCompressed = false;
		for(size_t s = 0; s < src.sequences.size(); ++s){
			if(!FillSequence(hier->sequences[s], src.sequences[s])){
				BRLOG("animation %s: bad track %s", name, src.sequences[s].name);
				continue;
			}
			++tracks;
		}
		// Движок читает несжатые кадры, поэтому и длительность считаем по ним.
		hier->RemoveQuaternionFlips();
		hier->CalcTotalTime();
	}

	CAnimManager::SetAnimationBlockInfo(blockIndex, first, (int32)file.animations.size());
	// The animations of Black Russia do not belong to a model of the original
	// game, so the associations have to be built on the skeleton of the
	// player model of the cache.
	CAnimManager::SetAnimationBlockANP3(blockIndex);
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
		// Имя члена архива содержит расширение: "ped.ani". Каталог ищет
		// члены по имени без учёта регистра, но с точным расширением.
		if(LoadBrAnimationFile(member.c_str()))
			++loaded;
		else
			++skipped;
	}
	BRLOG("loaded %d BR animation files (%d skipped), blocks=%d anims=%d",
	      loaded, skipped, CAnimManager::GetNumAnimBlocks(), CAnimManager::GetNumAnimations());
	return loaded;
}

} // namespace br
