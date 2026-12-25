# Android-сборка reVC с городом Black Russia

## Статус: CI зелёный, APK собран и проверен

Ран `51858684593` (commit `5e876ead`) — обе джобы успешны:
- `Build Android APK (debug)` — 3m21s
- `Build Android APK (release)` — 3m50s
- шаг `Verify game library and assets in APK` — пройден для обоих

Игра работает **только с файлами Black Russia**. GTA-данные (`gta_vc.dat`,
`gta3.img`) не нужны и не запрашиваются.

## Игра только на BR-файлах (commit `5e876ead`)

**Что было не так:** лаунчер требовал `data/gta_vc.dat` + `models/gta3.img`
и без них не давал запустить игру. Это требование пришло из upstream-ветки
(vanilla VC) и для Black Russia бессмысленно.

**BR-кэш самодостаточен** (проверено по реальному кэшу `run_pc/gamedata/files`):
- `data/` — `config.dat`, `GTA_VC.DAT`, `DEFAULT.DAT`, `object.dat`, `ped.dat`,
  `handling.cfg`, `surface.dat`, `particle.cfg`, `carcols.dat`, `map.zon`,
  `freeroam_miami.scm`, все `.ide`/`.ipl` карт BR
- `mesh/` — модели (`.bpc`), `textures/` — текстуры, `audio/` — звук
- `anim/ped.ani`, `models/coll/peds.col`, `models/*.txd`, `TEXT/*.gxt`

**Правки движка** (`src/core/CdStream_posix.cpp`):
1. `CdStreamInit` — раньше при отсутствии `models/gta3.img` был `ASSERT(0); return;`
   → потоковая подсистема не инициализировалась вообще. Теперь ставится
   **без образа** (новая функция `InitCdStreamWithoutImages`): модели BR идут
   мимо CdStream (свой путь `br::LoadModAsClump`), файлы кэша читаются как
   обычные файлы через `CFileMgr` (корень = `STORAGE_ROOT`).
2. `CdStreamAddImage` — раньше `assert(false)` при отсутствии файла образа.
   **Это была реальная блокирующая ошибка:** `data/config.dat` BR-кэша содержит
   `CDIMAGE mesh\br_cars_01_nologo.bpc` и `mesh\br_event_ny.bpc`, которых
   в кэше НЕТ → игра падала бы при старте на Android. Теперь отсутствие
   образа — не ошибка.
3. `GetGTA3ImgSize` — `ASSERT(gImgFiles[0] > 0)` → при 0 образов возвращает 0
   (`ms_imageSize` только сравнивается, деления на ноль нет).

**Правки лаунчера:**
- `hasGameFiles()` → ищет архивы BR (`mesh`/`textures`/`audio`: `.bpc`,
  `br_*.zip`, `common.zip`) вместо `gta_vc.dat`/`gta3.img`
- строки (ru/en) переписаны под BR-кэш

**Уже было BR-совместимо** (проверено):
- `Script.cpp:740` — fallback `main.scm` → `freeroam_miami.scm`
- `PlayerSkin.cpp:72` — fallback `player.mod` из `br_common.bpc`
- `FileLoader.cpp:126` — `LoadScene` пропускается, если есть BR-кэш
- `br_config.h` — «the cache is optional: when no .bpc container is found
  the loader simply finds nothing and the game runs as plain VC»

## Что сделано (6 коммитов)

1. `65198d8e` — инфраструктура Android из upstream + Android-стриминг города BR:
   - `android/launcher/app/CMakeLists.txt`: `add_subdirectory` игры (раньше был закомментирован → APK шёл без нативной игры)
   - пребилды SDL2/mpg123/OpenAL из `vendor/`, `OUTPUT_NAME revc` → `librevc.so`, фикс SONAME `libOpenAL64.so`/`libOpenAL32.so`
   - `app/build.gradle`: оба ABI, `assets.srcDir '../../../gamefiles'`
   - launcher Java: импорт папки игры через системный picker, передача пути как `--dir`
   - `tools/android/check_apk.py`: проверка APK
   - `src/core/FileLoader.cpp`: proximity-стриминг BR под Android (лимит 128 MiB, бюджет 4→12→32→2)
   - `src/core/config.h`: пулы под `#if defined ANDROID` (NUMBUILDINGS 36864, NUMCOLMODELS 8192)
   - `src/CMakeLists.txt`: `z` в Android link libs, `find_package(ZLIB)` только не-Android

2. `af24867c` — librw из субмодуля в дерево (269 файлов), новее upstream-версии

3. `dbdbee6f` — merge `66846b70` стратегией `ours`: upstream стал предком, дерево BR не тронуто

4. `fde9bd21` — закрывающая скобка в `FileLoader.cpp` (единственная ошибка компиляции CI)

5. `9d081e1f` — `ANDROID_BR_STATUS.md` (этот документ)

6. `5e876ead` — игра только на BR-файлах: CdStream без образа, лаунчер ищет
   кэш BR, строки переписаны

## Проверка APK (локально, из артефакта CI)

`librevc.so` arm64-v8a — 6.9 MB, armeabi-v7a — 4.67 MB.

BR-движок внутри:
- `br::Catalog::Init`, `br::Catalog::Read`, `br::GetCatalog`
- `CFileLoader::LoadBrWorld`
- `CFileLoader::StreamBrWorld` (3720 байт — Android-стриминг)
- `CFileLoader::ClearBrWorld`

Символы:
- `SDL_main` — экспортируется ✓
- `JNI_OnLoad` — есть ✓
- `Java_org_libsdl_app_SDLActivity_nativeSetupJNI` — **отсутствует** ✓ (была тень, из-за которой игра не стартовала)

DT_NEEDED: `liblog.so libGLESv3.so libOpenSLES.so libz.so libSDL2.so libOpenAL64.so libmpg123.so libm.so libdl.so libc.so`

Ассеты в APK: `assets/data/freeroam_miami.scm`, `assets/models/generic.txd`, `assets/gamecontrollerdb.txt`, шрифты/контроллеры/тексты.
GTA-данных (`gta_vc.dat`, `gta3.img`) в APK нет — как и задумано, игрок импортирует свои.

## Цепочка запуска BR на Android (проверена по коду)

`MainActivity` → `revc.gameDir` extra → `SDLActivity.getArguments()` → `--dir <gameRoot>`
→ `sdl2.cpp:1457` `setenv("STORAGE_ROOT", ...)` → `sdl2.cpp:1477` `br::InitFromStorage()`
→ `Catalog::Init(root)` → скан `<root>/mesh/*.bpc`, `<root>/textures`, `<root>/audio`

`hasGameFiles()` требует **архивы кэша BR** в `mesh`/`textures`/`audio` — GTA-данных не требует.

Порядок в лаунчере: сначала импорт игрока в `gameRoot`, потом `installSupportFiles()`
(assets перезаписывают одноимённые файлы — это файлы reVC: `freeroam_miami.scm`, `*.txd`).

## Осталось

- Установить APK на телефон, импортировать **только кэш BR** (папка с `mesh/`, `textures/`,
  `audio/`, `data/`, `models/`, `anim/`, `TEXT/`; ~1.3 ГБ) → проверить, что город грузится и стримится.
- Нужен `adb`/устройство (`adb devices` был пуст).
- Консультанту отправлен запрос (без ответа): про `FileLoader.cpp`/`config.h`/`CMakeLists.txt` в `66846b70` и про `tools/android/check_apk.py`.

## Подводные камни PowerShell

- `git push` пишет progress в stderr → «exit code 1» не значит ошибка
- сообщения коммита с кавычками ломают `git commit -m` → использовать `git commit -F <file>`
- `git diff --stat` без `--no-pager` может вернуть пустой вывод
- `git stash@{0}` нужно кавычить
- .NET API (`ZipFile::OpenRead`) не уважает `cd` — только абсолютные пути
- `git archive | tar` ломает бинарный поток на Windows → использовать `--format=zip` + `Expand-Archive`
