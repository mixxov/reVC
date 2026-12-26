# Android-сборка reVC с городом Black Russia

## Статус: игра запускается на телефоне с BR-кэшем; экран рисуется, город грузится

Телефон: TECNO LH7n, Android 14, arm64-v8a. Кэш Black Russia лежит в
`/sdcard/files` (2.4 ГБ) и читается **напрямую оттуда**, без копирования в
память приложения.

**Проверено на устройстве (локальная сборка release, commit `64dcfa95`):**
- лаунчер нашёл кэш: «Кэш Black Russia найден в /sdcard/files. Можно запускать.»
- ошибок шейдера `Symbol 'u_eye' redeclared` больше **нет** — исправление
  `545ec7e3` работает;
- игра стартовала, загрузила каталог BR: **42 архива, 58551 файл**,
  `selftest arrow.mod: variant=0, rw=6144 bytes, looksRW=1`
- загрузила 98 BR-анимаций (97 блоков, 1115 анимаций), процесс жив;
- город начал грузиться: BR-модели читаются (`br_land_243.mod`,
  `kor_rocks18.mod`, `NRock_ter486.mod`), зоны обрабатываются.

**Найденная причина падения при входе в город** — разбор backtrace из
`/data/tombstones` (`Fatal signal 11 (SIGSEGV), fault addr 0x1d`):

```
#00 CBaseModelInfo::GetModelType()      BaseModelInfo.h:55  <- ldrb w9, [x9, #0x1d]
#01 CObject::CObject(int, bool)          Object.cpp:92
#02 CPickup::GiveUsAPickUpObject(...)   Pickups.cpp:208
#03 CPickups::GenerateNewOne(...)        Pickups.cpp:896
#04 CRunningScript::ProcessCommands700To799(int)  Script3.cpp:2008
#05 CRunningScript::ProcessOneCommand()  Script.cpp:1045
...
#12 SDL_main                            sdl2.cpp
```

Скрипт создаёт pickup с моделью, которой **нет в кэше Black Russia**
(`RequestModel: unknown model id 32777` и т.п.). `CModelInfo::GetModelInfo()`
возвращает для такой модели `nil`, а `CObject::Init()` разыменовывал его
без проверки → SIGSEGV.

Игра работает **только с файлами Black Russia**. GTA-данные (`gta_vc.dat`,
`gta3.img`) не нужны и не запрашиваются.

## Игра только на BR-файлах (commit `5e876ead`)

**Что было не так:** лаунчер требовал `data/gta_vc.dat` + `models/gta3.img`
и без них не давал запустить игру. Это требование пришло из upstream-ветки
(vanilla VC) и для Black Russia бессмысленно.

**BR-кэш самодостаточен** (проверено по реальному кэшу `/sdcard/files`):
- `data/` — `config.dat`, `GTA_VC.DAT`, `DEFAULT.DAT`, `object.dat`, `ped.dat`,
  `handling.cfg`, `surface.dat`, `particle.cfg`, `carcols.dat`, `map.zon`,
  `freeroam_miami.scm`, все `.ide`/`.ipl` карт BR
- `mesh/` (13 `.bpc`), `textures/` (20 `.astc.bpc`), `audio/` — модели, текстуры, звук
- `models/*.txd`, `TEXT/*.gxt`, `anim/`, `models/coll/peds.col`

**Правки движка** (`src/core/CdStream_posix.cpp`):
1. `CdStreamInit` — раньше при отсутствии `models/gta3.img` был `ASSERT(0); return;`
   → потоковая подсистема не инициализировалась вообще. Теперь ставится
   **без образа** (новая функция `InitCdStreamWithoutImages`): модели BR идут
   мимо CdStream (свой путь `br::LoadModAsClump`), файлы кэша читаются как
   обычные файлы через `CFileMgr` (корень = `STORAGE_ROOT`).
2. `CdStreamAddImage` — раньше `assert(false)` при отсутствии файла образа.
   **Это была реальная блокирующая ошибка:** `data/config.dat` BR-кэша содержит
   `CDIMAGE mesh\br_cars_01_nologo.bpc` и `mesh\br_event_ny.bpc`, которых
   в кэше НЕТ. Теперь отсутствие образа — не ошибка.
3. `GetGTA3ImgSize` — `ASSERT(gImgFiles[0] > 0)` → при 0 образов возвращает 0.

## Что найдено на телефоне и исправлено после `d9304ae7`

1. **Scoped storage** (`d9304ae7`): приложение на Android 14 не может читать
   `/sdcard/files` без `MANAGE_EXTERNAL_STORAGE` (`Permission denied`), а
   копирование кэша (2.4 ГБ) в app-private storage не работало: папки
   принадлежат другому приложению, права на запись есть только у владельца.
   Лаунчер запрашивает разрешение один раз и передаёт путь к кэшу в
   `revc.gameDir`. Движок (`br::FindCacheRoot`, `CFileMgr`, `br_catalog`)
   берёт корень из `STORAGE_ROOT` и встаёт в него `mychdir`, потому что
   имена файлов приходят с обратным слешем (`data\config.dat`).

2. **Белый экран и падение `registerUniform`** (`545ec7e3`): из-за двух
   вещей в `src/extras/` (librw не менялся):
   - `src/extras/custompipes_gl.cpp` регистрировал `u_eye` без типа
     (`UNIFORM_NA`), а `gl3device.cpp:2054` — как `UNIFORM_VEC4`
     → `assert(u->type == type)` в `gl3shader.cpp:55` (краш debug-сборки).
   - `src/extras/shaders/obj/neoVehicle_vert.inc` и `neoGloss_vert.inc`
     объявляли `uniform vec3 u_eye;`, а `header_vs.inc:43` — `uniform vec4 u_eye;`
     → `Error in vertex shader: Symbol 'u_eye' redeclared` (белый экран в
     release, где `NDEBUG` отключает assert).
   Исправлено: кастомные pipe регистрируют `u_eye` как `UNIFORM_VEC4`,
   кастомные шейдеры используют `u_eye.xyz` из заголовка библиотеки.

## Что сделано (основные коммиты)

1. `65198d8e` — инфраструктура Android из upstream + Android-стриминг города BR
2. `af24867c` — librw из субмодуля в дерево (269 файлов)
3. `dbdbee6f` — merge `66846b70` стратегией `ours`: upstream стал предком, дерево BR не тронуто
4. `fde9bd21` — закрывающая скобка в `FileLoader.cpp`
5. `9d081e1f`, `c83fc21f` — этот документ
6. `5e876ead` — игра только на BR-файлах: CdStream без образа, лаунчер ищет кэш BR
7. `39f5f3b3`, `b0bac8c9`, `d9304ae7` — единый поиск корня кэша (`br_root`),
   отладочная информация и лог реестра uniform'ов, чтение кэша напрямую с карты
8. `545ec7e3` — исправление дубликата `u_eye` в кастомных pipe и шейдерах
9. `64dcfa95` — проверка доступности Actions на форке

## Исправление падения при входе в город (NULL model info)

Black Russia не содержит всех ванильных моделей. `CModelInfo::GetModelInfo(id)`
возвращает `nil` для отсутствующей модели (`ms_modelInfoPtrs[id] == nil`).
Скрипты города BR создают pickup'ы с такими id (`RequestModel: unknown model id`),
и код разыменовывал `nil` без проверки.

Изменённые файлы (librw не тронут):

| Файл | Что исправлено |
|---|---|
| `src/objects/Object.cpp` | `CObject::Init()` — **причина падения**: `GetModelInfo(...)->GetModelType()` |
| `src/modelinfo/ModelIndices.h` | `IsGlass()` — `mi->IsBuilding()` без проверки на `nil` |
| `src/modelinfo/ModelInfo.cpp` | `IsBoatModel/IsBikeModel/IsCarModel/IsHeliModel/IsPlaneModel` |
| `src/core/Streaming.cpp` | `SetModelIsDeletable`, `SetModelTxdIsDeletable`, `SetMissionDoesntRequireModel`, выбор файлов для загрузки |
| `src/entities/Entity.cpp` | `CEntity::PreRender()` — `GetNum2dEffects()` |
| `src/renderer/Particle.cpp` | `AddSteamsFromGround()` |
| `src/renderer/Coronas.cpp` | рендер бликов |
| `src/vehicles/Automobile.cpp` | `SetBumperDamage`, `SetDoorDamage` |

## Проверка APK

Локальная release-сборка только `arm64-v8a` (GitHub Actions на форке отключён):

```
BUILD SUCCESSFUL
app/build/intermediates/apk/release/app-release.apk   12 204 259 байт
lib/arm64-v8a/librevc.so 3 767 976, libSDL2.so, libOpenAL64.so, libmpg123.so
assets/data/freeroam_miami.scm, assets/models/generic.txd, assets/gamecontrollerdb.txt
GTA-данных в APK нет
```

Проверка на устройстве (TECNO LH7n, Android 14):

```
adb -s <device> shell appops set com.revc.game MANAGE_EXTERNAL_STORAGE allow
adb -s <device> logcat -c
adb -s <device> shell am start -n com.revc.game/.MainActivity
adb -s <device> shell input tap 1225 1010   # кнопка «ЗАПУСТИТЬ ИГРУ»
adb -s <device> logcat -d -v brief | Select-String 'BRCACHE|BRTRACE|reVC'
adb -s <device> shell screencap -p /sdcard/shot.png
adb -s <device> pull /sdcard/shot.png
```

Экран блокируется: `input keyevent KEYCODE_WAKEUP`, `wm dismiss-keyguard`,
`cmd statusbar collapse`.

Чтобы поймать backtrace: `adb logcat -v brief > log.txt` в файл **до** запуска
(буфер logcat переполняется, и падение теряется).

Символизация backtrace (unstripped `librevc.so` + `llvm-addr2line`):

```
llvm-addr2line.exe -f -C -i -e <unstripped librevc.so> 0x21fb60
```

## Осталось

- Включить заново workflow «reVC Android» на `mixxov/reVC` (GitHub отключил
  его на форке из-за Scale of GitHub Actions Usage; через API с токеном
  `egormixov52-hash` не включается — нужна сессия владельца `mixxov`).
- Пересобрать и поставить APK с исправлением NULL model info на устройство,
  убедиться, что город доходит до игрового экрана.

## Подводные камни PowerShell

- `git push` пишет progress в stderr → «exit code 1» не значит ошибка
- сообщения коммита с кавычками ломают `git commit -m` → использовать `git commit -F <file>`
- `git diff --stat` без `--no-pager` может вернуть пустой вывод
- .NET API (`ZipFile::OpenRead`) не уважает `cd` — только абсолютные пути
- `if (...) { } | Out-String` — синтаксическая ошибка
- `cd` внутри `shell` с `.\gradlew.bat` не работает → использовать `workdir`
- Повторная проверка доступности Actions: баннер «scale of GitHub Actions usage» ещё активен.
