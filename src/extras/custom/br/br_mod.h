// br_mod.h — Black Russia .mod (модели): TEA-подобный шифр + нормализация RW.
//
// Слои (проверено на реальных файлах newcache/mesh/*.bpc):
//   заголовок 28 байт → TEA-блоки по 0x800 → RenderWare-поток.
//
// Заголовок:
//   0x00 u32 magic = 0xAB921033
//   0x04 u32 length   (длина RW-потока после заголовка)
//   0x08 u32 blocks    (сколько блоков по 0x800 зашифровано)
//   0x0C 16 байт резерв (нули)
//
// Шифр — модифицированный TEA:
//   - 8-байтные цепочки внутри блока 0x800,
//   - sum стартует с delta*rounds и УБЫВАЕТ,
//   - порядок операций переставлен,
//   - шифруется ровно blocks*0x800 байт, хвост открыт.
//   Вариант ключа в файле не хранится — детектим перебором по валидному
//   RW-заголовку. На всех проверенных моделях — variant 0.
//
// Отличие от стокового RenderWare (обе ловушки — по эталону brformats.h):
//   1) size чанка НЕ включает 12-байтный заголовок: next = off + 12 + size;
//   2) Struct (id=0x01) — ЛИСТ: внутрь не рекурсим.
#pragma once

#include <cstdint>
#include <vector>

namespace br {

static const uint32_t MOD_MAGIC = 0xAB921033;
static const uint32_t MOD_KEY_XOR = 0x12913AFB;
static const uint32_t MOD_KEY_RAW[4] = {0x6ED9EE7A, 0x930C666B, 0x930E166B, 0x4709EE79};
static const uint32_t MOD_HDR = 0x1C;
static const uint32_t MOD_BLOCK = 0x800;
static const int MOD_KEY_VARIANTS = 15;

enum {
	BR_RW_STRUCT = 0x01,
	BR_RW_STRING = 0x02,
	BR_RW_EXTENSION = 0x03,
	BR_RW_CAMERA = 0x05,
	BR_RW_TEXTURE = 0x06,
	BR_RW_MATERIAL = 0x07,
	BR_RW_MATLIST = 0x08,
	BR_RW_FRAMELIST = 0x0E,
	BR_RW_GEOMETRY = 0x0F,
	BR_RW_CLUMP = 0x10,
	BR_RW_LIGHT = 0x12,
	BR_RW_ATOMIC = 0x14,
	BR_RW_GEOMLIST = 0x1A,
	BR_RW_UVANIMDICT = 0x2B,
};

bool IsBrMod(const uint8_t *buf, size_t size);

// Подбирает вариант ключа по первым 16 байтам payload.
// Возвращает вариант 0..14, -2 если не зашифровано, -1 если не распознано.
int DetectKeyVariant(const uint8_t *buf, size_t size);

// Расшифровывает .mod на месте и оставляет в `out` RW-поток длиной length.
// Возвращает true при успехе.
bool DecryptMod(const uint8_t *buf, size_t size, std::vector<uint8_t> &out, int *variantOut = nullptr);

// Приводит BR-RW чанки к «классическому» соглашению librw (size += 12).
//
// НЕ ВЫЗЫВАТЬ при загрузке моделей! BR и librw используют одно и то же
// соглашение (size НЕ включает 12-байтный заголовок — сверено с эталоном
// brformats.h:writeNode). Прибавка 12 сдвигает чтение на 12 байт дальше и
// даёт stack corruption. Функция оставлена только для отладочной сверки
// формата; путь загрузки её не использует (см. br_bridge.cpp:LoadModAsClump).
bool NormalizeRwSizes(std::vector<uint8_t> &buf, size_t length);

// Проверка «похоже на RW-поток» (CLUMP / UVANIMDICT + валидный libid).
bool LooksLikeRwStream(const uint8_t *p, size_t size);

// Разбор дерева чанков для отладки/валидации (пишет в лог).
void DumpChunkTree(const uint8_t *p, size_t size, int maxDepth = 3);

} // namespace br
