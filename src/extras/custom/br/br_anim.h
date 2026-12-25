// br_anim.h — загрузка анимаций Black Russia (формат ANP3).
//
// BR не использует GTA3-архивы анимаций (ANIM\PED.IFP и т.д.). Вместо них
// в mesh/br_anim.bpc лежат 98 файлов *.ani в собственном формате ANP3:
// заголовок, список анимаций, в каждой — список дорожек (костей), в каждой
// — массив ключевых кадров.
//
// Формат ключа (int16, совпадает с KeyFrameCompressed в движке reVC):
//   rotation   — 4 x int16, деление на 4096;
//   translation— 3 x int16, деление на 1024 (только у дорожек типа 4);
//   time       — int16, деление на 60 (абсолютное время кадра).
//
// Загрузчик кладёт данные в CAnimBlendHierarchy в сжатом виде
// (KeyFrameCompressed / KeyFrameTransCompressed): движок сам распакует их
// через CAnimBlendSequence::Uncompress() при первом использовании.
#pragma once

#include <cstdint>

namespace br {

// Загружает все .ani из BR-каталога в анимационный менеджер движка.
// Возвращает число загруженных блоков.
int LoadBrAnimations();

// Загружает один .ani по имени (без расширения) в анимационный менеджер.
// Возвращает true при успехе.
bool LoadBrAnimationFile(const char *name);

} // namespace br
