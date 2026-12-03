# Prepara las dependencias de GonxoVisual en la carpeta external\ (no se sube a GitHub).
#   - openFrameworks 0.12.1 para Visual Studio (con sus librerías)
#   - ofxImGui (jvcleave, rama develop) fijado en un commit concreto
# Se puede ejecutar las veces que haga falta: solo descarga lo que falte.
# Uso: powershell -ExecutionPolicy Bypass -File scripts\setup.ps1

param(
    [string]$OfVersion = "0.12.1",
    [string]$ImGuiCommit = "45935a43e49e5d002658915fa5c22e72962dcffa"
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # sin esto Invoke-WebRequest es muy lento
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$root = Split-Path -Parent $PSScriptRoot
$ext = Join-Path $root "external"
$of = Join-Path $ext "openFrameworks"
$stamp = Join-Path $ext "versiones.txt"
New-Item -ItemType Directory -Force -Path $ext | Out-Null

function Expand-Zip($zip, $dest, [string[]]$exclude = @()) {
    # tar (incluido en Windows 10/11) descomprime mucho más rápido que Expand-Archive
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    $tar = Join-Path $env:SystemRoot "System32\tar.exe"   # el tar de Windows entiende ZIP
    if (Test-Path $tar) {
        $targs = @("-xf", $zip, "-C", $dest)
        foreach ($e in $exclude) { $targs += @("--exclude", $e) }
        & $tar @targs | Out-Null
        return ($LASTEXITCODE -eq 0)
    }
    Expand-Archive -Path $zip -DestinationPath $dest -Force | Out-Null
    return $true
}

# --- openFrameworks -------------------------------------------------------
$ofLib = Join-Path $of "libs\openFrameworksCompiled\project\vs\openframeworksLib.vcxproj"
if (-not (Test-Path $ofLib)) {
    $zip = Join-Path $ext "of.zip"
    $url = "https://github.com/openframeworks/openFrameworks/releases/download/$OfVersion/of_v${OfVersion}_vs_release.zip"
    if ((Test-Path $zip) -and ((Get-Item $zip).Length -gt 600MB)) {
        Write-Host "Usando la descarga anterior de openFrameworks."
    } else {
        Write-Host "Descargando openFrameworks $OfVersion (unos 700 MB, solo la primera vez)..."
        Invoke-WebRequest -Uri $url -OutFile $zip
    }
    $tmp = Join-Path $ext "of_tmp"
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
    Write-Host "Descomprimiendo..."
    # Las carpetas de otras plataformas no hacen falta en Windows y algunas traen
    # enlaces que Windows no puede crear (por ejemplo libs\libpng\lib\emscripten).
    $skip = @("*/emscripten/*", "*/emscripten", "*/examples/*", "*/lib/osx/*", "*/lib/macos/*", "*/lib/ios/*",
              "*/lib/tvos/*", "*/lib/android/*", "*/lib/linux*/*", "*/lib/msys2/*")
    $ok = Expand-Zip $zip $tmp $skip
    $inner = Get-ChildItem $tmp -Directory | Select-Object -First 1
    $check = if ($inner) { Join-Path $inner.FullName "libs\openFrameworksCompiled\project\vs\openframeworksLib.vcxproj" } else { "" }
    if (-not $inner -or -not (Test-Path $check)) {
        throw "No se pudo descomprimir $zip. Borra la carpeta external y vuelve a intentarlo."
    }
    if (-not $ok) { Write-Host "Aviso: algunos archivos de otras plataformas no se descomprimieron; no hacen falta en Windows." }
    $inner = Get-ChildItem $tmp -Directory | Select-Object -First 1
    if (Test-Path $of) { Remove-Item -Recurse -Force $of }
    Move-Item $inner.FullName $of
    Remove-Item -Recurse -Force $tmp
    Remove-Item -Force $zip
    # Los ejemplos de openFrameworks no hacen falta y ocupan mucho
    $examples = Join-Path $of "examples"
    if (Test-Path $examples) { Remove-Item -Recurse -Force $examples }
} else {
    Write-Host "openFrameworks ya está preparado."
}

# --- ofxImGui -------------------------------------------------------------
$imgui = Join-Path $of "addons\ofxImGui"
$imguiStamp = Join-Path $imgui "GONXO_COMMIT.txt"
$haveCommit = if (Test-Path $imguiStamp) { (Get-Content $imguiStamp -Raw).Trim() } else { "" }
if ($haveCommit -ne $ImGuiCommit) {
    Write-Host "Descargando ofxImGui ($($ImGuiCommit.Substring(0,7)))..."
    $zip = Join-Path $ext "ofxImGui.zip"
    Invoke-WebRequest -Uri "https://github.com/jvcleave/ofxImGui/archive/$ImGuiCommit.zip" -OutFile $zip
    $tmp = Join-Path $ext "imgui_tmp"
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
    if (-not (Expand-Zip $zip $tmp)) { throw "No se pudo descomprimir $zip" }
    $inner = Get-ChildItem $tmp -Directory | Select-Object -First 1
    if (Test-Path $imgui) { Remove-Item -Recurse -Force $imgui }
    Move-Item $inner.FullName $imgui
    Remove-Item -Recurse -Force $tmp
    Remove-Item -Force $zip
    Set-Content -Path $imguiStamp -Value $ImGuiCommit
} else {
    Write-Host "ofxImGui ya está preparado."
}

Set-Content -Path $stamp -Value "openFrameworks $OfVersion`r`nofxImGui $ImGuiCommit"
Write-Host "Dependencias listas en $ext"
