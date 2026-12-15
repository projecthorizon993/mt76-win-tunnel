# Uninstalls mt76-win-tunnel and removes shortcuts.
$ErrorActionPreference = 'SilentlyContinue'
$dest = "$env:ProgramFiles\mt76-win-tunnel"

Get-Process Mt76Control, mt76-tunnel, mt76_win_engine | Stop-Process -Force
Remove-Item "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\mt76 Control.lnk" -Force
Remove-Item "$env:PUBLIC\Desktop\mt76 Control.lnk" -Force
if (Test-Path $dest) { Remove-Item $dest -Recurse -Force }
Write-Host "mt76-win-tunnel uninstalled."
