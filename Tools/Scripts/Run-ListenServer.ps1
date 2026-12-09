<#
.SYNOPSIS  Startet Host (Listen Server) und einen Client als Standalone-Instanzen (M1 Test 8).
.PARAMETER Map  Kartenname (Standard: L_Test_Framework)
#>
param(
  [string]$EnginePath = 'F:\UE5\UE_5.8',
  [string]$Map = '/Game/Ashfall/Maps/L_Test_Framework'
)
$Project = Resolve-Path (Join-Path $PSScriptRoot '..\..\Ashfall.uproject')
$Editor = Join-Path $EnginePath 'Engine\Binaries\Win64\UnrealEditor.exe'
Start-Process $Editor -ArgumentList "`"$Project`"", "$Map`?listen", '-game', '-log', '-windowed', '-ResX=960', '-ResY=540', '-WinX=0', '-WinY=50'
Start-Sleep -Seconds 20
Start-Process $Editor -ArgumentList "`"$Project`"", '127.0.0.1', '-game', '-log', '-windowed', '-ResX=960', '-ResY=540', '-WinX=970', '-WinY=50'
