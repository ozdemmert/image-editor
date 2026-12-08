# OpenCV'yi (yalnizca core + imgproc) Qt'nin MinGW derleyicisiyle statik derler.
# Bir kez calistirmak yeterli. Kaynak: deps\opencv-src  ->  Kurulum: deps\opencv
param(
    [string]$QtRoot  = "C:\Qt",
    [string]$Version = "4.10.0"
)
# Not: Windows PowerShell 5.1'de "Stop" modu cmake uyarilarini (stderr) hata sayar;
# bu yuzden hatalar $LASTEXITCODE ile kontrol ediliyor.
$ErrorActionPreference = "Continue"

$root    = Split-Path $PSScriptRoot -Parent
$deps    = Join-Path $root "deps"
$src     = Join-Path $deps "opencv-src"
$build   = Join-Path $deps "opencv-build"
$install = Join-Path $deps "opencv"

$env:PATH = "$QtRoot\Tools\mingw1310_64\bin;$QtRoot\Tools\CMake_64\bin;$QtRoot\Tools\Ninja;$env:PATH"

if (-not (Test-Path $src)) {
    git clone --depth 1 --branch $Version https://github.com/opencv/opencv.git $src
    if ($LASTEXITCODE) { throw "OpenCV indirilemedi" }
}

cmake -S $src -B $build -G Ninja `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_INSTALL_PREFIX="$install" `
    -DBUILD_SHARED_LIBS=OFF `
    -DBUILD_LIST="core,imgproc" `
    -DBUILD_TESTS=OFF -DBUILD_PERF_TESTS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_DOCS=OFF `
    -DBUILD_opencv_apps=OFF -DBUILD_JAVA=OFF -DBUILD_opencv_python3=OFF `
    -DWITH_JPEG=OFF -DWITH_PNG=OFF -DWITH_TIFF=OFF -DWITH_WEBP=OFF -DWITH_OPENJPEG=OFF `
    -DWITH_JASPER=OFF -DWITH_OPENEXR=OFF -DWITH_AVIF=OFF -DWITH_IMGCODEC_HDR=OFF `
    -DWITH_IPP=OFF -DWITH_ITT=OFF -DWITH_OPENCL=OFF -DWITH_EIGEN=OFF `
    -DWITH_ADE=OFF -DWITH_PROTOBUF=OFF -DWITH_FFMPEG=OFF -DWITH_MSMF=OFF -DWITH_DSHOW=OFF `
    -DOPENCV_ENABLE_ALLOCATOR_STATS=OFF -DCV_TRACE=OFF
if ($LASTEXITCODE) { throw "OpenCV yapilandirilamadi" }

cmake --build $build --target install --parallel
if ($LASTEXITCODE) { throw "OpenCV derlenemedi" }

Write-Host "OpenCV hazir: $install"
