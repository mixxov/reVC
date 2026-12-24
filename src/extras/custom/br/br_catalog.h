// br_catalog.h — каталог Black Russia .bpc-архивов.
//
// Открывает все контейнеры кеша (mesh/*.bpc, textures/*.astc.bpc,
// audio/samples/*.bpc, gui.bpc, common.zip) и отдаёт членов по имени.
// Приоритет архивов — порядок добавления (first wins).
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "br_zip.h"

namespace br {

class Catalog {
public:
	// root — каталог с данными игры (например /sdcard/reVC).
	// Возвращает число открытых архивов; 0 — кеша нет.
	int Init(const char *root);

	const ZipEntry *Find(const char *name) const;
	bool Read(const char *name, std::vector<uint8_t> &out);

	int ArchiveCount() const { return (int)m_archives.size(); }
	int MemberCount() const;

	// Доступ к архивам по индексу — нужен офлайн-проверкам (br_selftest).
	const ZipArchive *ArchiveAt(int index) const;

	// Имена членов всех архивов (в порядке архивов). Может быть дорого на
	// больших кешах — использовать только в инструментах.
	void CollectMemberNames(std::vector<std::string> &out) const;

	void DumpStats() const;      // debug(): сколько архивов/членов
	bool SelfTestArrow();        // smoke: расшифровать arrow.mod

private:
	std::vector<std::unique_ptr<ZipArchive>> m_archives;
};

Catalog &GetCatalog();

// Инициализация из STORAGE_ROOT (Android: /sdcard/reVC). Пишет статистику
// и делает smoke-разбор arrow.mod, если кеш найден.
bool InitFromStorage();

// RpClumpStreamRead — только после rsRWINITIALIZE.
void DebugLoadModelAfterRw();

} // namespace br
