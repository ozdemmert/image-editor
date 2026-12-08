# Uygulamayi Release modda derler ve calismaya hazir klasoru dist\ImagEditor icine kurar.
#   powershell -ExecutionPolicy Bypass -File scripts\build.ps1              -> dist\ImagEditor\ImagEditor.exe
#   powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Installer   -> ayrica dist\ImagEditor-<surum>-setup.exe
param(
    [string]$QtRoot    = "C:\Qt",
    [string]$QtVersion = "6.12.0",
    [switch]$Installer
)
$ErrorActionPreference = "Continue"

$root   = Split-Path $PSScriptRoot -Parent
$build  = Join-Path $root "build\release"
$dist   = Join-Path $root "dist\ImagEditor"
$qtDir  = "$QtRoot\$QtVersion\mingw_64"

$env:PATH = "$qtDir\bin;$QtRoot\Tools\mingw1310_64\bin;$QtRoot\Tools\CMake_64\bin;$QtRoot\Tools\Ninja;$env:PATH"

if (-not (Test-Path (Join-Path $root "deps\opencv"))) {
    & (Join-Path $PSScriptRoot "build-opencv.ps1") -QtRoot $QtRoot
    if ($LASTEXITCODE) { exit 1 }
}

cmake -S $root -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$qtDir"
if ($LASTEXITCODE) { Write-Error "Yapilandirma basarisiz"; exit 1 }

cmake --build $build --parallel
if ($LASTEXITCODE) { Write-Error "Derleme basarisiz"; exit 1 }

if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item (Join-Path $build "ImagEditor.exe") $dist

# Yalnizca gereken Qt DLL'leri ve eklentileri kopyalanir (ag, SVG, dokunmatik ve
# SQLite disindaki SQL suruculeri uygulamada kullanilmadigi icin disarida birakilir).
# Qt'nin kendi Turkce metinleri (Evet/Hayir vb.) icin yalnizca "tr" cevirisi eklenir.
windeployqt --release --translations tr --no-system-d3d-compiler --no-opengl-sw `
    --skip-plugin-types tls,networkinformation,generic,iconengines `
    --exclude-plugins qsqlibase,qsqlmimer,qsqloci,qsqlodbc,qsqlpsql,qsvg,qgif,qmodernwindowsstyle `
    (Join-Path $dist "ImagEditor.exe")
if ($LASTEXITCODE) { Write-Error "windeployqt basarisiz"; exit 1 }

Write-Host ""
Write-Host "Hazir: $dist\ImagEditor.exe"

if ($Installer) {
    $iscc = @(
        (Get-Command iscc.exe -ErrorAction SilentlyContinue).Source,
        "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "$env:ProgramFiles\Inno Setup 6\ISCC.exe"
    ) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
    if (-not $iscc) { Write-Error "Inno Setup 6 bulunamadi (winget install JRSoftware.InnoSetup)"; exit 1 }

    # Surum CMakeLists.txt'teki project(... VERSION x.y.z) satirindan okunur.
    $version = (Select-String -Path (Join-Path $root "CMakeLists.txt") -Pattern 'project\(\S+ VERSION ([\d\.]+)').Matches[0].Groups[1].Value
    $setupName = "ImagEditor-$version-setup.exe"
    $target = Join-Path $root "dist\$setupName"

    # Once gecici klasore derlenir; yalnizca basariyla biterse dist'e tasinir.
    # Boylece yarida kesilen bir derleme bozuk bir setup.exe birakmaz.
    $staging = Join-Path $build "installer"
    if (Test-Path $staging) { Remove-Item $staging -Recurse -Force }
    if (Test-Path $target) { Remove-Item $target -Force }

    Write-Host "Kurulum dosyasi derleniyor (1-2 dakika surebilir)..."
    & $iscc /Q "/DAppVersion=$version" "/O$staging" (Join-Path $root "installer\ImagEditor.iss")
    if ($LASTEXITCODE -or -not (Test-Path (Join-Path $staging $setupName))) {
        Write-Error "Kurulum dosyasi olusturulamadi"; exit 1
    }
    Move-Item (Join-Path $staging $setupName) $target -Force
    Write-Host "Kurulum: $target"
}
