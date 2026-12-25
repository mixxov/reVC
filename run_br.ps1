# Запуск PC-сборки Black Russia с локальным BR-кэшем.
#
# Кэш выкачан с телефона (/sdcard/files) в gamedata\files. Здесь:
#   * STORAGE_ROOT  -> корень игровых файлов (движок читает data/, models/);
#   * BR-каталог   -> mesh/, textures/, audio/, gui.bpc (ищется в STORAGE_ROOT).
#
# Использование: powershell -File run_br.ps1 [-Renderer gl3|d3d9] [-Seconds 30]
#                            [-NoFrontend] [-SystemGL] [-Debug] [-Shot]

param(
    [ValidateSet("gl3", "d3d9")]
    [string]$Renderer = "gl3",
    [int]$Seconds = 30,
    [string]$Storage = "",
    [string]$RunDir = "",
    [switch]$NoFrontend,
    [switch]$SystemGL,
    [switch]$Debug,
    [switch]$Shot
)

$ErrorActionPreference = "Continue"

# Скриншот окна игры: PrintWindow копирует содержимое окна в bitmap.
function Save-WindowShot {
    param([IntPtr]$Handle, [string]$Path)
    try {
        Add-Type -AssemblyName System.Drawing
        $rect = New-Object System.Drawing.Rectangle
        $src = @"
using System;
using System.Runtime.InteropServices;
public class Win {
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
}
"@
        Add-Type -TypeDefinition $src -ErrorAction SilentlyContinue
        $r = New-Object Win+RECT
        if (-not [Win]::GetWindowRect($Handle, [ref]$r)) { return $false }
        $w = $r.Right - $r.Left
        $h = $r.Bottom - $r.Top
        if ($w -le 0 -or $h -le 0) { return $false }
        $bmp = New-Object System.Drawing.Bitmap($w, $h)
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $dc = $g.GetHdc()
        # flag 2 = PW_RENDERFULLCONTENT (нужен для OpenGL-контекста)
        [void][Win]::PrintWindow($Handle, $dc, 2)
        $g.ReleaseHdc($dc)
        $g.Dispose()
        $bmp.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
        return $true
    } catch {
        return $false
    }
}

$root = "D:\oldrussia 2.0"
if ($RunDir -ne "") {
    $run = $RunDir
} else {
    $run = Join-Path $root "run_$Renderer"
}

if (-not (Test-Path $run)) {
    Write-Error "Нет папки запуска: $run"
    exit 1
}

$exe = Join-Path $run "reVC.exe"
if (-not (Test-Path $exe)) {
    Write-Error "Нет reVC.exe в $run"
    exit 1
}

# Движок читает data/ и models/ относительно рабочей папки, а не из
# STORAGE_ROOT: без этих файлов падает на CdStreamAddImage("MODELS\GTA3.IMG")
# ещё до загрузки мира, и в логе остаётся только smoke-тест arrow.mod.
$modelFiles = @("gta3.img", "gta3.dir", "txd.img", "txd.dir", "HUD.TXD", "FONTS.TXD")
$modelDir = Join-Path $run "models"
if (-not (Test-Path $modelDir)) {
    New-Item -ItemType Directory -Path $modelDir | Out-Null
}
foreach ($f in $modelFiles) {
    $target = Join-Path $modelDir $f
    if (Test-Path $target) { continue }
    $src = Join-Path "D:\oldrussia 2.0\run_pc\gamedata\files\models" $f
    if (Test-Path $src) {
        Copy-Item $src $target -Force
        Write-Host "models\$f : добавлен"
    }
}

# Отладчик-лаунчер: ловит fast-fail (0xC0000409), который не ловится
# обработчиками исключений внутри процесса.
$debugger = "C:\Users\mixov\AppData\Local\Temp\opencode\br_debug.exe"
if ($Debug) {
    if (-not (Test-Path $debugger)) {
        Write-Error "Нет отладчика: $debugger"
        exit 1
    }
    $launcher = $debugger
} else {
    $launcher = $exe
}

# Корень игровых файлов: data/, models/, TEXT/ и BR-кэш (mesh/, textures/).
if ($Storage -ne "") {
    $storage = $Storage
} else {
    $storage = Join-Path $root "run_pc\gamedata\files"
}
if (-not (Test-Path $storage)) {
    Write-Error "Нет выкачанного кэша: $storage"
    exit 1
}

$env:STORAGE_ROOT = $storage

# Ключ расшифровки common.zip (берём из файла, если есть).
$keyFile = Join-Path $storage "br_common.key"
if (Test-Path $keyFile) {
    $key = [System.IO.File]::ReadAllText($keyFile).Trim()
    if ($key) { $env:BR_COMMON_KEY = $key }
}

# Black Russia не содержит GTA3-фронтенда: его текстуры либо отсутствуют,
# либо лежат в BR-кэше в формате .btx, который ванильный фронтенд не читает.
# Поэтому по умолчанию стартуем сразу в мир BR.
if ($NoFrontend) {
    $env:BR_NO_FRONTEND = "1"
} else {
    Remove-Item Env:\BR_NO_FRONTEND -ErrorAction SilentlyContinue
}

# Ассерты не должны показывать модальное окно: в этом режиме движок
# пишет "[ASSERT] ..." в stderr и продолжает работу.
$env:BR_NO_ASSERT_DIALOG = "1"

# Mesa llvmpipe: Intel HD 3000 (Sandy Bridge) не умеет ASTC, а весь
# BR-текстурный кэш в формате ASTC. Mesa даёт OpenGL 4.5 с ASTC.
if (-not $SystemGL -and (Test-Path (Join-Path $run "opengl32.dll"))) {
    $env:GALLIUM_DRIVER = "llvmpipe"
    $env:LIBGL_ALWAYS_SOFTWARE = "1"
    $env:MESA_GL_VERSION_OVERRIDE = "4.5"
    $env:MESA_GLSL_VERSION_OVERRIDE = "450"
    $gl = "Mesa llvmpipe (local)"
} else {
    Remove-Item Env:\GALLIUM_DRIVER -ErrorAction SilentlyContinue
    Remove-Item Env:\LIBGL_ALWAYS_SOFTWARE -ErrorAction SilentlyContinue
    $gl = "system OpenGL"
}

Write-Host "Renderer : $Renderer"
Write-Host "Storage  : $storage"
Write-Host "BR key   : $(if ($env:BR_COMMON_KEY) { 'set' } else { '(none)' })"
Write-Host "GL       : $gl"
Write-Host "Front end: $(if ($env:BR_NO_FRONTEND) { 'skipped (BR)' } else { 'GTA3' })"
Write-Host "Debug    : $(if ($Debug) { 'on (br_debug)' } else { 'off' })"
Write-Host ""

$out = Join-Path $run "br_run_out.log"
$err = Join-Path $run "br_run_err.log"
Remove-Item $out, $err -Force -ErrorAction SilentlyContinue

if ($Debug) {
    $argList = @("`"$exe`"")
} else {
    $argList = @()
}

$proc = Start-Process -FilePath $launcher -ArgumentList $argList -WorkingDirectory $run `
    -RedirectStandardOutput $out -RedirectStandardError $err -PassThru

Write-Host "PID $($proc.Id) запущен, ждём $Seconds с ..."
$deadline = (Get-Date).AddSeconds($Seconds)
$shotTaken = $false
while ((Get-Date) -lt $deadline) {
    Start-Sleep -Seconds 2
    if ($proc.HasExited) {
        Write-Host "Процесс завершился, код $($proc.ExitCode) (0x$('{0:X8}' -f $proc.ExitCode))"
        break
    }
    $p = Get-Process -Id $proc.Id -ErrorAction SilentlyContinue
    if ($p) {
        $w = $p.MainWindowTitle
        Write-Host ("  ... окно: '{0}'  CPU {1:N1}s" -f $w, $p.CPU)
    }
    # Скриншот окна: снимаем один раз, когда окно уже появилось.
    if ($Shot -and -not $shotTaken) {
        $p = Get-Process -Id $proc.Id -ErrorAction SilentlyContinue
        if ($p -and $p.MainWindowHandle -ne 0) {
            $png = Join-Path $run "br_shot.png"
            if (Save-WindowShot $p.MainWindowHandle $png) {
                Write-Host "  скриншот: $png"
                $shotTaken = $true
            }
        }
    }
}

if (-not $proc.HasExited) {
    Write-Host "Останавливаем процесс..."
    Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "=== stderr (хвост) ==="
if (Test-Path $err) { Get-Content $err -Tail 60 }
Write-Host ""
Write-Host "=== stdout (хвост) ==="
if (Test-Path $out) { Get-Content $out -Tail 40 }
Write-Host ""

# Отдельно: маркеры BR-трассировки и ассерты - они важнее прочего шума.
Write-Host "=== [BRTRACE] / [BRWORLD] / [BRCACHE] / [ASSERT] ==="
$markers = @()
foreach ($f in @($out, $err)) {
    if (Test-Path $f) {
        $markers += Get-Content $f | Where-Object { $_ -match "\[(BRTRACE|BRWORLD|BRCACHE|ASSERT)\]" }
    }
}
if ($markers.Count -gt 0) {
    $markers | Select-Object -Last 40
} else {
    Write-Host "(нет)"
}
