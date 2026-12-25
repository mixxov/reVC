#include "common.h"

#include "ModelInfo.h"
#include "AnimManager.h"
#include "VisibilityPlugins.h"

void
CWeaponModelInfo::SetAnimFile(const char *file)
{
	if(strcasecmp(file, "null") == 0)
		return;

	m_animFileName = new char[strlen(file)+1];
	strcpy(m_animFileName, file);
	m_animFileConverted = false;
}

void
CWeaponModelInfo::ConvertAnimFileIndex(void)
{
	// The union holds either the animation file name or its block index,
	// and Black Russia converts the model infos once per IPL. See
	// CBaseModelInfo::m_animFileConverted.
	if(m_animFileConverted)
		return;

	if(m_animFileIndex != -1){
		// we have a string pointer in that union
		char *name = m_animFileName;
		int32 index = CAnimManager::GetAnimationBlockIndex(name);
		delete[] name;
		m_animFileName = nil;
		m_animFileIndex = index;
	}
	m_animFileConverted = true;
}

void
CWeaponModelInfo::Init(void)
{
	CSimpleModelInfo::Init();
	SetWeaponInfo(0);
}

void
CWeaponModelInfo::SetWeaponInfo(int32 weaponId)
{
	m_atomics[2] = (RpAtomic*)weaponId;
}

eWeaponType
CWeaponModelInfo::GetWeaponInfo(void)
{
	return (eWeaponType)(uintptr)m_atomics[2];
}

void
CWeaponModelInfo::SetAtomic(int n, RpAtomic *atomic)
{
	CSimpleModelInfo::SetAtomic(n, atomic);
	CVisibilityPlugins::SetAtomicRenderCallback(atomic, CVisibilityPlugins::RenderWeaponCB);
}

