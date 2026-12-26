# SPDX-License-Identifier: GPL-3.0-or-later
# Windows x64. Point DigammaRoot at a Digamma-PC 0.5.4 source checkout with the
# native library already built by build_pc.py. No game or user profile required.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$DigammaRoot,
    [string]$Compiler,
    [string]$OutDir,
    [switch]$Test
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version Latest
if (!$OutDir) { $OutDir=Join-Path $PSScriptRoot 'build' }
$root=(Resolve-Path -LiteralPath $DigammaRoot).Path
if (!$Compiler) { $Compiler=Join-Path $root 'build\toolchain\bin\x86_64-w64-mingw32-clang.exe' }
$pc=Join-Path $root 'pc'
$archive=Join-Path $root 'build\pc\libdigamma.a'
foreach($file in $Compiler,$archive,"$pc\retro.c","$pc\states.c","$pc\sound.c") {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Missing build input $file" }
}
[void][IO.Directory]::CreateDirectory($OutDir)
$OutDir=(Resolve-Path -LiteralPath $OutDir).Path
$windres=Join-Path (Split-Path -Parent $Compiler) 'x86_64-w64-mingw32-windres.exe'
Push-Location -LiteralPath $PSScriptRoot
try {
    & $windres -i skins.rc -O coff -o "$OutDir\skins.res.o"
    if ($LASTEXITCODE -ne 0) { throw 'TV skin resource build failed' }
} finally { Pop-Location }
# Build a private copy of the libretro front end so core-managed battery
# data uses the same isolated TV folder as the explicit .srm and .sav files.
$retro=[IO.File]::ReadAllText("$pc\retro.c")
$before='snprintf(core.save_dir, sizeof core.save_dir, "%s\\saves", dir);'
$after='snprintf(core.save_dir, sizeof core.save_dir, "%s\\TV\\saves", dir);'
if (!$retro.Contains($before)) { throw 'Unsupported Digamma-PC save path layout.' }
$choice='size_t n = strcspn(start, "|");'
if (!$retro.Contains($choice)) { throw 'Unsupported Digamma-PC core option layout.' }
$retro='#include "tv_core_options.h"'+[Environment]::NewLine+$retro.Replace($choice,'start = tv_core_choice(v->key, start); '+$choice)
[IO.File]::WriteAllText("$OutDir\retro_tv.c",$retro.Replace($before,$after))
$flags=@('-std=gnu11','-finput-charset=UTF-8','-O2','-Wall','-Wextra',"-I$root","-I$pc","-I$PSScriptRoot",
  '-ffunction-sections','-fdata-sections','-DDIGAMMA_HAVE_GBA','-DDIGAMMA_HAVE_NES','-DDIGAMMA_HAVE_SNES',
  '-DDIGAMMA_HAVE_GENESIS','-static','-Wl,--gc-sections','-Wl,--no-insert-timestamp','-s')
$units=@("$PSScriptRoot\vsrf.c","$OutDir\retro_tv.c","$pc\states.c","$pc\sound.c","$OutDir\skins.res.o","$PSScriptRoot\ui.c")
$libs=@($archive,'-lwinmm','-lxinput1_4','-lwindowscodecs','-lbcrypt','-lshlwapi','-lshell32',
    '-lgdiplus','-lgdi32','-luser32','-lole32','-lmsimg32')
& $Compiler @flags -o "$OutDir\DigammaTV.exe" -mwindows -municode "$PSScriptRoot\player.c" @units @libs
if ($LASTEXITCODE -ne 0) { throw 'Player build failed' }
if ($Test) {
    & $Compiler @flags -o "$OutDir\test.exe" "$PSScriptRoot\test.c" @units @libs
    if ($LASTEXITCODE -ne 0) { throw 'Player test build failed' }
    $fixture=Join-Path $OutDir ('test-'+[guid]::NewGuid().ToString('N').Substring(0,8))
    [void][IO.Directory]::CreateDirectory("$fixture\roms")
    foreach ($system in 'GB','GBC','GBA','NES','SNES','Genesis') {
        $demo=Get-ChildItem -LiteralPath "$root\build\pc\tests\roms\$system" -File -Filter "Digamma-$system-demo.*"
        if (!$demo) { throw "Missing generated Digamma homebrew demo for $system" }
        [void][IO.Directory]::CreateDirectory("$fixture\roms\$system")
        Copy-Item -LiteralPath $demo.FullName -Destination "$fixture\roms\$system"
    }
    & "$OutDir\test.exe" $fixture
    if ($LASTEXITCODE -ne 0) { throw 'Built-in core checks failed' }
    $bundle="$root\build\pc\Digamma\cores"
    if (Test-Path -LiteralPath "$bundle\mgba_libretro.dll") {
        [void][IO.Directory]::CreateDirectory("$fixture\cores")
        foreach ($core in 'sameboy','mgba','mesen','bsnes','genesis_plus_gx') {
            Copy-Item -LiteralPath "$bundle\${core}_libretro.dll" -Destination "$fixture\cores"
        }
        & "$OutDir\test.exe" $fixture retro
        if ($LASTEXITCODE -ne 0) { throw 'Libretro checks failed' }
    } else { Write-Warning 'Optional Digamma-PC libretro bundle unavailable. Only built-in core tests ran.' }
    $sandbox=Join-Path $fixture 'host\mods\Digamma-Desktop'
    [void][IO.Directory]::CreateDirectory($sandbox)
    Copy-Item -LiteralPath "$OutDir\DigammaTV.exe" -Destination $sandbox
    Copy-Item -LiteralPath "$fixture\roms" -Destination $sandbox -Recurse
    & "$OutDir\test.exe" $fixture process
    if ($LASTEXITCODE -ne 0) { throw 'Standalone process checks failed' }
    Write-Output "Isolated test profile $fixture"
}
Get-FileHash -LiteralPath "$OutDir\DigammaTV.exe" | Select-Object -ExpandProperty Hash
