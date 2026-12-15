# Builds mt76_regproxy.dll (UMDF 2.31) and validates mt76_regproxy.inf.
# Automatically falls back to Microsoft.Windows.WDK.x64 NuGet if WDK is not preinstalled.
$ErrorActionPreference = 'Stop'

$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$umdfVersion = '2.31'
$umdfMajor, $umdfMinor = $umdfVersion.Split('.')

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsRoot = $env:VSINSTALLDIR
if (-not $vsRoot -and (Test-Path $vswhere)) {
  $vsRoot = & $vswhere -products * -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
}
if (-not $vsRoot) { throw "MSVC Build Tools not found" }
$msvc = Get-ChildItem "$vsRoot\VC\Tools\MSVC" -Directory | Sort-Object Name | Select-Object -Last 1
$cl = "$($msvc.FullName)\bin\Hostx64\x64\cl.exe"

$kit = "${env:ProgramFiles(x86)}\Windows Kits\10"
$kitVersion = Get-ChildItem "$kit\Include" -Directory |
              Where-Object { Test-Path "$($_.FullName)\um\windows.h" } |
              Sort-Object Name | Select-Object -Last 1 -ExpandProperty Name
if (-not $kitVersion) { throw "Windows SDK not found under $kit" }

$wdk = $kit
if (-not (Test-Path "$wdk\Include\wdf\umdf\$umdfVersion")) {
  $nugetDir = Join-Path $repo 'third_party\wdk-nuget'
  $wdk = Join-Path $nugetDir 'wdk\c'
  if (-not (Test-Path "$wdk\Include\wdf\umdf\$umdfVersion")) {
    Write-Host "WDK not preinstalled; fetching Microsoft.Windows.WDK.x64 NuGet..."
    New-Item -ItemType Directory -Force $nugetDir | Out-Null
    $nupkg = Join-Path $nugetDir 'wdk.nupkg'
    Invoke-WebRequest -Uri 'https://www.nuget.org/api/v2/package/Microsoft.Windows.WDK.x64' -OutFile $nupkg
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::ExtractToDirectory($nupkg, $nugetDir, $true)
    $wdk = Join-Path $nugetDir 'wdk\c'
    if (-not (Test-Path "$wdk\Include\wdf\umdf\$umdfVersion")) {
      $found = Get-ChildItem $nugetDir -Recurse -Directory -Filter $umdfVersion |
               Where-Object { $_.FullName -match 'umdf' } | Select-Object -First 1
      if (-not $found) { throw "UMDF $umdfVersion headers not found in NuGet package" }
      $wdk = Split-Path (Split-Path (Split-Path (Split-Path $found.FullName -Parent) -Parent) -Parent) -Parent
    }
  }
}

$env:INCLUDE = @(
  "$($msvc.FullName)\include",
  "$kit\Include\$kitVersion\ucrt",
  "$kit\Include\$kitVersion\um",
  "$kit\Include\$kitVersion\shared",
  "$wdk\Include\wdf\umdf\$umdfVersion"
) -join ';'

$env:LIB = @(
  "$($msvc.FullName)\lib\x64",
  "$kit\Lib\$kitVersion\ucrt\x64",
  "$kit\Lib\$kitVersion\um\x64",
  "$wdk\Lib\wdf\umdf\x64\$umdfVersion"
) -join ';'

$out = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force $out | Out-Null

Push-Location $out
try {
  & $cl /nologo /W4 /WX /wd4324 /O2 /GS /guard:cf /Zi /MT `
    /DUNICODE /D_UNICODE /D_AMD64_ /D_WIN64 `
    "/DUMDF_VERSION_MAJOR=$umdfMajor" "/DUMDF_VERSION_MINOR=$umdfMinor" `
    "/Fd$out\mt76_regproxy.pdb" "$PSScriptRoot\regproxy.c" `
    /link /DLL "/OUT:$out\mt76_regproxy.dll" /SUBSYSTEM:WINDOWS /GUARD:CF /DEBUG /INCREMENTAL:NO /OPT:REF /OPT:ICF `
    WdfDriverStubUm.lib ntdll.lib mincore.lib
  if ($LASTEXITCODE -ne 0) { throw "regproxy.c compile failed ($LASTEXITCODE)" }
} finally {
  Pop-Location
}

Copy-Item "$PSScriptRoot\mt76_regproxy.inf" $out -Force

$infVerif = Get-ChildItem $wdk -Recurse -Filter 'infverif.exe' -ErrorAction SilentlyContinue |
            Where-Object { $_.FullName -match 'x64' } | Select-Object -First 1 -ExpandProperty FullName
if ($infVerif) {
  & $infVerif /v "$out\mt76_regproxy.inf"
  if ($LASTEXITCODE -ne 0) { throw "infverif failed ($LASTEXITCODE)" }
} else {
  Write-Warning "infverif.exe not found; skipped INF validation"
}

Get-ChildItem $out -Include *.dll, *.inf -Recurse | Select-Object Name, Length
