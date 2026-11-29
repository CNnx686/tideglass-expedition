param(
    [string] $CocosRoot = $env:COCOS2DX_ROOT,
    [ValidateRange(1, 32)] [int] $Jobs = 4
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $repo 'build'
$distDir = Join-Path $repo 'dist'
$gameDir = Join-Path $distDir 'Tideglass'
$zipPath = Join-Path $distDir 'Tideglass-win32.zip'

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (!(Test-Path -LiteralPath $vswhere)) { throw 'Install Visual Studio 2022 with Desktop development with C++ and CMake tools.' }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath
if (!$vs) { throw 'Install the x86/x64 MSVC compiler and CMake tools in Visual Studio.' }
& (Join-Path $vs 'Common7/Tools/Launch-VsDevShell.ps1') -Arch x86 -HostArch amd64 -SkipAutomaticLocation
$env:VSLANG = '1033'

$configure = @('-S', $repo, '-B', $buildDir, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DTIDEGLASS_BUILD_GAME=ON', '-DBUILD_TESTING=ON')
if ($CocosRoot) { $configure += "-DCOCOS2DX_ROOT_PATH=$((Resolve-Path -LiteralPath $CocosRoot).Path)" }
cmake @configure
if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
cmake --build $buildDir --parallel $Jobs
if ($LASTEXITCODE) { throw 'Compilation failed.' }
ctest --test-dir $buildDir --output-on-failure --no-tests=error
if ($LASTEXITCODE) { throw 'Tests failed.' }
cmake --install $buildDir --prefix $gameDir
if ($LASTEXITCODE) { throw 'Packaging failed.' }
Compress-Archive -LiteralPath $gameDir -DestinationPath $zipPath -Force
Write-Output "Game: $gameDir/Tideglass.exe"
Write-Output "Archive: $zipPath"
