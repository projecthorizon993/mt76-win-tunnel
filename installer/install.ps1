# Installs mt76-win-tunnel (UI + Tunnel + Radio Engine + Wintun + optional UMDF Driver).
param(
  [switch]$InstallDriver
)
$ErrorActionPreference = 'Stop'

# Ensure Administrator
$principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
  $argList = "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`""
  if ($InstallDriver) { $argList += " -InstallDriver" }
  Start-Process powershell.exe -Verb RunAs -ArgumentList $argList
  exit 0
}

$src = Split-Path $PSScriptRoot -Parent
$dest = "$env:ProgramFiles\mt76-win-tunnel"
Write-Host "Installing mt76-win-tunnel to $dest..."
New-Item -ItemType Directory -Force -Path "$dest\bin", "$dest\driver" | Out-Null

Copy-Item "$src\bin\*" "$dest\bin\" -Recurse -Force
Copy-Item "$src\driver\*" "$dest\driver\" -Recurse -Force
Copy-Item "$PSScriptRoot\uninstall.ps1" "$dest\uninstall.ps1" -Force

if ($InstallDriver) {
  Write-Host "Staging UMDF driver package via pnputil..."
  & pnputil.exe /add-driver "$dest\driver\mt76_regproxy.inf" /install
}

# Create Start Menu & Desktop shortcuts for Mt76Control.exe
$ws = New-Object -ComObject WScript.Shell
$startMenu = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs"
foreach ($lnkPath in @("$startMenu\mt76 Control.lnk", "$env:PUBLIC\Desktop\mt76 Control.lnk")) {
  $lnk = $ws.CreateShortcut($lnkPath)
  $lnk.TargetPath = "$dest\bin\Mt76Control.exe"
  $lnk.WorkingDirectory = "$dest\bin"
  $lnk.Description = "mt76 Windows Control & Tunnel (MT7920 / MT7925)"
  $lnk.Save()
}

Write-Host "Installed! Launch 'mt76 Control' from your Desktop or Start Menu."
