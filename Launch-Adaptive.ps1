param(
    [ValidateSet('fit','16:9','21:9','32:9','off')][string]$Aspect,
    [switch]$Interpolate,
    [switch]$Build
)
$ErrorActionPreference='Stop'
$gameRoot=$PSScriptRoot
$engineRoot=Join-Path (Split-Path $gameRoot -Parent) '_wt-mmx2-adaptive-engine'
$toolRoot='C:\msys64\mingw64\bin'
$originalPath=$env:PATH
$originalAspect=$env:MMX2_WIDESCREEN
$originalInterpolation=$env:MMX2_INTERPOLATE
try {
    $env:PATH="$toolRoot;C:\Windows\System32;C:\Windows;$originalPath"
    Push-Location -LiteralPath $gameRoot
    if($Build) {
        if(!(Test-Path -LiteralPath "$gameRoot/recomp-ui/src/recomp_launcher.h")) {
            throw 'Initialize the pinned UI first: git submodule update --init recomp-ui'
        }
        & "$toolRoot\cmake.exe" -G Ninja -S $engineRoot -B "$engineRoot/build" "-DCMAKE_C_COMPILER=$toolRoot/gcc.exe" "-DCMAKE_CXX_COMPILER=$toolRoot/g++.exe" "-DCMAKE_MAKE_PROGRAM=$toolRoot/ninja.exe" -DGBRECOMP_RECOMP_UI=ON -DRECOMP_UI_ENABLE_MODS=ON "-DRECOMP_UI_ROOT=$gameRoot/recomp-ui"
        if($LASTEXITCODE){throw 'Engine configuration failed'}
        & "$toolRoot\ninja.exe" -C "$engineRoot/build" gbrecomp
        if($LASTEXITCODE){throw 'Recompiler build failed'}
        & "$engineRoot/build/bin/gbrecomp.exe" --config megaman_xtreme2.toml
        if($LASTEXITCODE){throw 'Generation failed'}
        & "$toolRoot\cmake.exe" -G Ninja -S generated_adaptive -B generated_adaptive/build "-DCMAKE_C_COMPILER=$toolRoot/gcc.exe" "-DCMAKE_CXX_COMPILER=$toolRoot/g++.exe" "-DCMAKE_MAKE_PROGRAM=$toolRoot/ninja.exe" -DGBRECOMP_RECOMP_UI=ON -DRECOMP_UI_ENABLE_MODS=ON "-DRECOMP_UI_ROOT=$gameRoot/recomp-ui"
        if($LASTEXITCODE){throw 'Game configuration failed'}
        & "$toolRoot\ninja.exe" -C generated_adaptive/build
        if($LASTEXITCODE){throw 'Game build failed'}
    }
    # Optional overrides seed the Mods controls; ordinary launches retain the
    # saved checkbox/aspect selection. The UI can change either before Play.
    if($PSBoundParameters.ContainsKey('Aspect')){$env:MMX2_WIDESCREEN=$Aspect}
    if($PSBoundParameters.ContainsKey('Interpolate')){$env:MMX2_INTERPOLATE=[string][int]$Interpolate.IsPresent}
    $romPath=Join-Path $gameRoot 'roms/Megaman Xtreme 2 (U) [C][!].gbc'
    if(!(Test-Path -LiteralPath $romPath -PathType Leaf)){throw "ROM missing: $romPath"}
    if(!(Test-Path -LiteralPath "$gameRoot/generated_adaptive/build/Megaman_Xtreme_2.exe" -PathType Leaf)){throw 'Build the experiment first with -Build'}
    [System.IO.File]::WriteAllText("$gameRoot/generated_adaptive/build/rom.cfg",$romPath)
    & "$gameRoot/generated_adaptive/build/Megaman_Xtreme_2.exe"
} finally {
    Pop-Location
    $env:PATH=$originalPath
    $env:MMX2_WIDESCREEN=$originalAspect
    $env:MMX2_INTERPOLATE=$originalInterpolation
}
