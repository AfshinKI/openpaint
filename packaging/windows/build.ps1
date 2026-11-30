# SPDX-License-Identifier: GPL-3.0-or-later
param([Parameter(Mandatory=$true)][string]$Version, [string]$Suffix = '')
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path "$PSScriptRoot/../..").Path
Set-Location $root
$vswhere = "${env:ProgramFiles(x86)}/Microsoft Visual Studio/Installer/vswhere.exe"
$vs = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio 2022 C++ tools are required' }
$devshell = Join-Path $vs 'Common7/Tools/Launch-VsDevShell.ps1'
& $devshell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
python -m venv build/tooling
& build/tooling/Scripts/python.exe -m pip install -r packaging/windows/requirements.txt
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
& build/vcpkg/vcpkg.exe install --triplet x64-windows --overlay-triplets="$root/packaging/windows/triplets" --x-manifest-root="$root/packaging/windows" --x-install-root="$root/build/windows-deps"
$env:PATH = "$root/build/windows-deps/x64-windows/bin;" + $env:PATH
cmake -S . -B build/windows -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DCMAKE_PREFIX_PATH="$qt" -DCMAKE_TOOLCHAIN_FILE="$root/build/vcpkg/scripts/buildsystems/vcpkg.cmake" -DVCPKG_MANIFEST_MODE=OFF -DVCPKG_OVERLAY_TRIPLETS="$root/packaging/windows/triplets" -DVCPKG_INSTALLED_DIR="$root/build/windows-deps" -DVCPKG_TARGET_TRIPLET=x64-windows -DOPENPAINT_INSTALL_KIND=windows -DOPENPAINT_VERSION_SUFFIX="$Suffix"
cmake --build build/windows --parallel 3
$validationFailed = $false
foreach ($target in @('format-check', 'qml-lint')) {
    try {
        cmake --build build/windows --target $target
    } catch {
        $validationFailed = $true
        Write-Warning "$target failed; native tests and packaging will still run for diagnosis. $($_.Exception.Message)"
    }
}
$env:QT_QPA_PLATFORM = 'offscreen'
$env:QT_QUICK_BACKEND = 'software'
# The offscreen FreeType database does not use Windows' installed-font registry.
$env:QT_QPA_FONTDIR = Join-Path $env:WINDIR 'Fonts'
$testFonts = Get-ChildItem $env:QT_QPA_FONTDIR -File | Where-Object { $_.Extension -in @('.ttf', '.otf') }
if (-not $testFonts) { throw 'Windows system fonts are required for native text tests.' }
try {
    ctest --test-dir build/windows --output-on-failure --no-tests=error --output-junit "$root/build/windows/test-results.xml"
} catch {
    $validationFailed = $true
    Write-Warning "Native tests failed; packaging will still run for diagnosis. $($_.Exception.Message)"
} finally {
    Get-ChildItem build/windows/test-logs/*.txt -ErrorAction SilentlyContinue | ForEach-Object {
        Write-Host "QtTest log: $($_.Name)"
        Get-Content $_.FullName
    }
}
$iscc = "${env:ProgramFiles(x86)}/Inno Setup 6/ISCC.exe"
if (-not (Test-Path $iscc)) { throw 'Inno Setup 6 is required' }
& build/tooling/Scripts/python.exe tools/package_windows.py --qt "$qt" --build "$root/build/windows" --vcpkg "$root/build/vcpkg" --installed "$root/build/windows-deps" --version "$Version" --iscc "$iscc"
if ($validationFailed) { throw 'Windows validation failed; packaging diagnostics do not make this build releasable.' }
