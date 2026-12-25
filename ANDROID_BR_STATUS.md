# Android-сборка reVC с городом Black Russia

## Статус: CI зелёный, APK собран и проверен

Ран `51855261490` (commit `fde9bd21`) — обе джобы успешны:
- `Build Android APK (debug)` — 3m19s
- `Build Android APK (release)` — 4m21s
- шаг `Verify game library and assets in APK` — пройден для обоих

## Что сделано (4 коммита)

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

`hasGameFiles()` требует `data/gta_vc.dat` + `models/gta3.img` (свои данные игрока) — кэш BR в `mesh/` не блокируется.

## Осталось

- Установить APK на телефон, импортировать папку с GTA-данными + кэшем BR (`mesh/br_map_*.bpc`, ~1.3 ГБ) → проверить, что город грузится и стримится.
- Нужен `adb`/устройство (`adb devices` был пуст).
- Консультанту отправлен запрос (без ответа): про `FileLoader.cpp`/`config.h`/`CMakeLists.txt` в `66846b70` и про `tools/android/check_apk.py`.

## Подводные камни PowerShell

- `git push` пишет progress в stderr → «exit code 1» не значит ошибка
- сообщения коммита с кавычками ломают `git commit -m` → использовать `git commit -F <file>`
- `git diff --stat` без `--no-pager` может вернуть пустой вывод
- `git stash@{0}` нужно кавычить
- .NET API (`ZipFile::OpenRead`) не уважает `cd` — только абсолютные пути
- `git archive | tar` ломает бинарный поток на Windows → использовать `--format=zip` + `Expand-Archive`
