<#
.SYNOPSIS  Startet nur einen Client und verbindet sich mit einem laufenden Host (M1 Test 5, Rejoin).
.PARAMETER HostAddress  Adresse des Hosts (Standard: 127.0.0.1)
#>
param(
  [string]$EnginePath = 'F:\UE5\UE_5.8',
  [string]$HostAddress = '127.0.0.1'
)
$Project = Resolve-Path (Join-Path $PSScriptRoot '..\..\Ashfall.uproject')
$Editor = Join-Path $EnginePath 'Engine\Binaries\Win64\UnrealEditor.exe'
Start-Process $Editor -ArgumentList "`"$Project`"", $HostAddress, '-game', '-log', '-windowed', '-ResX=960', '-ResY=540', '-WinX=970', '-WinY=50'
