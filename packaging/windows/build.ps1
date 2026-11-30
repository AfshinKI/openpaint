# SPDX-License-Identifier: GPL-3.0-or-later
param([Parameter(Mandatory=$true)][string]$Version, [string]$Suffix = '')
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path "$PSScriptRoot/../..").Path
Set-Location $root
$vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio 2022 C++ tools are required' }
$devcmd = Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
cmd /s /c "`"`"$devcmd`" -arch=amd64 -host_arch=amd64 >nul && set`"" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { [Environment]::SetEnvironmentVariable($matches[1], $matches[2], 'Process') }
}
python -m venv build/tooling
& build/tooling/Scripts/python.exe -m pip install -r tools/requirements-dev.txt cmake==3.30.5 ninja==1.11.1.1
$env:PATH = "$root/build/tooling/Scripts;" + $env:PATH
& build/tooling/Scripts/python.exe -m aqt install-qt windows desktop 6.12.1 win64_msvc2022_64 --outputdir build/qt --modules qtimageformats --archives qtbase qtdeclarative qtsvg qttools qtimageformats
$qt = "$root/build/qt/6.12.1/msvc2022_64"
$env:PATH = "$qt/bin;" + $env:PATH
$manifest = Get-Content packaging/windows/vcpkg.json | ConvertFrom-Json
$env:VCPKG_DISABLE_METRICS = '1'
$env:VCPKG_BINARY_SOURCES = 'clear'
git clone --filter=blob:none https://github.com/microsoft/vcpkg.git build/vcpkg
git -C build/vcpkg checkout --detach $manifest.'builtin-baseline'
& build/vcpkg/bootstrap-vcpkg.bat -disableMetrics
& build/vcpkg/vcpkg.exe install --triplet x64-windows --x-manifest-root="$root/packaging/windows" --x-install-root="$root/build/windows-deps"
$env:PATH = "$root/build/windows-deps/x64-windows/bin;" + $env:PATH
cmake -S . -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_PREFIX_PATH="$qt" -DCMAKE_TOOLCHAIN_FILE="$root/build/vcpkg/scripts/buildsystems/vcpkg.cmake" -DVCPKG_MANIFEST_MODE=OFF -DVCPKG_INSTALLED_DIR="$root/build/windows-deps" -DVCPKG_TARGET_TRIPLET=x64-windows -DOPENPAINT_INSTALL_KIND=windows -DOPENPAINT_VERSION_SUFFIX="$Suffix"
cmake --build build/windows --parallel 3
cmake --build build/windows --target format-check qml-lint
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_QUICK_BACKEND = 'software'
ctest --test-dir build/windows --output-on-failure --no-tests=error
$iscc = "${env:ProgramFiles(x86)}/Inno Setup 6/ISCC.exe"
if (-not (Test-Path $iscc)) { throw 'Inno Setup 6 is required' }
& build/tooling/Scripts/python.exe tools/package_windows.py --qt "$qt" --build "$root/build/windows" --vcpkg "$root/build/vcpkg" --installed "$root/build/windows-deps" --version "$Version" --iscc "$iscc"
