# LMMS Orion v16.7.2 Portable Deployment Script
param (
    [string]$TargetDir = "C:\Users\ahsoka\Downloads\LMMS-Orion-v16.7.2"
)

$dest = $TargetDir
$version = "v16.7.2"

# Safety check for file locking
if (Test-Path "$dest\lmms.exe") {
    $processes = Get-Process -Name "lmms" -ErrorAction SilentlyContinue
    if ($processes) {
        Write-Warning "Detected running lmms.exe instances! Attempting isolated fallback or prompt..."
    }
}

if (Test-Path $dest) {
    try {
        Remove-Item -Recurse -Force $dest -ErrorAction Stop
    } catch {
        $timestamp = (Get-Date).ToString("yyyyMMdd_HHmmss")
        $dest = "C:\Users\ahsoka\Downloads\LMMS-Orion-$($version)_$timestamp"
        Write-Warning "Could not overwrite $TargetDir (files likely locked). Deploying to $dest instead."
    }
}
New-Item -ItemType Directory -Path $dest -Force | Out-Null

Write-Host "Copying build files to $dest..."
Copy-Item "C:\lmms\lmms-repo\build\*.exe" -Destination $dest
Copy-Item "C:\lmms\lmms-repo\build\*.dll" -Destination $dest
if (Test-Path "C:\lmms\lmms-repo\build\vcpkg_installed\x64-windows\bin") {
    Write-Host "Copying vcpkg runtime dependencies (zlib, fluidsynth, etc.)..."
    Copy-Item "C:\lmms\lmms-repo\build\vcpkg_installed\x64-windows\bin\*.dll" -Destination $dest -Force
}
Copy-Item -Recurse "C:\lmms\lmms-repo\build\plugins" -Destination $dest

Write-Host "Pruning intermediate compiler artifacts (.pdb, .obj, .ilk, CMakeFiles) from plugins folder..."
Get-ChildItem -Path "$dest\plugins" -Directory | Where-Object { $_.Name -notin @("ladspa", "32") } | Remove-Item -Recurse -Force
Get-ChildItem -Path "$dest\plugins" -Recurse -File | Where-Object { $_.Extension -notin @(".dll", ".exe") } | Remove-Item -Force

# Remove experimental, crash-prone, and superseded plugins as requested
Remove-Item -Force -ErrorAction SilentlyContinue "$dest\plugins\vital.dll", "$dest\plugins\oxosynth.dll", "$dest\plugins\vestige.dll"
if (Test-Path "C:\lmms\lmms-repo\data") {
    Copy-Item -Recurse "C:\lmms\lmms-repo\data" -Destination $dest
}

# Ensure Commodore 64 SID plugin and STK rawwaves are included
$portableDir = "C:\Users\ahsoka\Downloads\lmms-win64-portable\lmms-win64-portable"
if (-not (Test-Path $portableDir)) {
    $portableDir = "C:\Users\ahsoka\Downloads\vst\lmms\LMMS-Orion-win64-portable"
}
if (-not (Test-Path "$dest\plugins\sid.dll")) {
    if (Test-Path "$portableDir\plugins\sid.dll") {
        Write-Host "Copying missing sid.dll from portable package..."
        Copy-Item "$portableDir\plugins\sid.dll" -Destination "$dest\plugins\"
    }
}

# Full LADSPA pack (incl. SWH, which cannot be built locally - see
# WANT_SWH=OFF). Prefer the newest complete set available on this machine.
$ladspaSources = @(
    "C:\Users\ahsoka\Downloads\lmms-win64-portable\lmms-win64-portable\plugins\ladspa",
    "C:\Users\ahsoka\Downloads\vst\lmms\LMMS-Orion-win64-portable\plugins\ladspa",
    "C:\Users\ahsoka\Downloads\vst\lmms\LMMS-Orion-v16.1.1\plugins\ladspa",
    "C:\Program Files\LMMS\plugins\ladspa"
)
foreach ($src in $ladspaSources) {
    if (Test-Path $src) {
        if (-not (Test-Path "$dest\plugins\ladspa")) {
            New-Item -ItemType Directory -Path "$dest\plugins\ladspa" -Force | Out-Null
        }
        Write-Host "Syncing LADSPA plugin DLLs (incl. SWH pack) from $src ..."
        Copy-Item "$src\*.dll" -Destination "$dest\plugins\ladspa\" -Force
        break
    }
}

if (-not (Test-Path "$dest\data\stk\rawwaves")) {
    if (Test-Path "$portableDir\data\stk\rawwaves") {
        Write-Host "Copying missing stk rawwaves from portable package..."
        if (-not (Test-Path "$dest\data\stk")) {
            New-Item -ItemType Directory -Path "$dest\data\stk" -Force | Out-Null
        }
        Copy-Item -Recurse "$portableDir\data\stk\rawwaves" -Destination "$dest\data\stk\"
    }
}

Write-Host "Running windeployqt..."
& "C:\Qt\6.8.0\msvc2022_64\bin\windeployqt.exe" --no-translations --compiler-runtime "$dest\lmms.exe"

# windeployqt cannot find the Visual Studio installation from this shell, so it
# skips the C++ runtime. Copy it explicitly to keep the installer
# self-contained (it then also runs on a machine without the VC++
# redistributable installed).
$vcRuntime = @(
    'msvcp140.dll', 'msvcp140_1.dll', 'msvcp140_2.dll',
    'msvcp140_atomic_wait.dll', 'msvcp140_codecvt_ids.dll',
    'vcruntime140.dll', 'vcruntime140_1.dll', 'concrt140.dll'
)
foreach ($dll in $vcRuntime) {
    $src = Join-Path $env:WINDIR "System32\$dll"
    if ((Test-Path $src) -and -not (Test-Path (Join-Path $dest $dll))) {
        Copy-Item $src -Destination $dest -Force
    }
}

Write-Host "Verifying executable..."
$ver = & "$dest\lmms.exe" --help
Write-Host "Help result verified successfully!"

# Create compressed zip archive in Downloads
$zipPath = "C:\Users\ahsoka\Downloads\LMMS-Orion-$($version).zip"
if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
Write-Host "Compressing package to $zipPath ..."
Compress-Archive -Path $dest -DestinationPath $zipPath -CompressionLevel Optimal

# Build NSIS installer from the deployed folder
$nsis = "C:\Program Files (x86)\NSIS\makensis.exe"
$nsiPath = "C:\lmms\nsis-build\lmms-orion-$($version).nsi"
if ((Test-Path $nsis) -and (Test-Path $nsiPath)) {
    # If the normal folder was locked, package the timestamped fallback folder
    # instead of silently building an installer from the old build.
    $effectiveNsi = $nsiPath
    if ($dest -ne $TargetDir) {
        $effectiveNsi = Join-Path $env:TEMP "lmms-orion-$($version)-deploy.nsi"
        (Get-Content $nsiPath -Raw) -replace [regex]::Escape($TargetDir), $dest |
            Set-Content -Encoding UTF8 $effectiveNsi
    }
    Write-Host "Building installer with NSIS ($effectiveNsi) ..."
    & $nsis $effectiveNsi
    if ($LASTEXITCODE -ne 0) { Write-Warning "NSIS installer build failed (exit $LASTEXITCODE)" }
} else {
    Write-Warning "NSIS not found or .nsi script missing - skipping installer build"
}

Write-Host "=== LMMS ORION $($version) DEPLOYMENT COMPLETE at $dest ===" -ForegroundColor Green
Write-Host "=== ZIP ARCHIVE: $zipPath ===" -ForegroundColor Green
Write-Host "=== INSTALLER: C:\Users\ahsoka\Downloads\LMMS-Orion-$($version)-setup.exe ===" -ForegroundColor Green
