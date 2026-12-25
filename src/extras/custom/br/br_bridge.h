// br_bridge.h — мост Black Russia -> движок reVC/prime-engine.
//
// Позволяет загрузить одну модель .mod прямо как RpClump (минуя пустой .img).
// Это первый видимый результат: модель на экране.
#pragma once

#include "rwcore.h"
#include "rpworld.h"

namespace br {

// Загружает <name>.mod из BPC-каталога, расшифровывает TEA, нормализует
// RW-чанки и читает через librw. Возвращает nullptr при ошибке.
RpClump *LoadModAsClump(const char *name);
RpClump *LoadPedClump(const char *name);
RpClump *LoadVehicleClump(const char *name);

// A skinned instance with its own HAnim interpolator and anim blend data.
RpClump *LoadAnimationRig(const char *name);
void DestroyAnimationRig(RpClump *rig);

// Writes the names of the bones of the model to the log.
int brDumpFrameNames(RpClump *clump);

// Отладочная загрузка в CGame::InitialiseOnceAfterRW (лежит за #ifdef BR_DEBUG_LOAD).
void DebugLoadFirstModel();

} // namespace br
