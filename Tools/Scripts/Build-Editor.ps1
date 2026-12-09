<#
.SYNOPSIS  Baut AshfallEditor Win64 Development.
.PARAMETER EnginePath  UE-Root (Standard: F:\UE5\UE_5.8)
.PARAMETER AllowParallelEditor  Setzt -NoHotReloadFromIDE, noetig wenn ein anderer UE-Editor derselben Engine mit Live Coding offen ist.
#>
param(
  [string]$EnginePath = 'F:\UE5\UE_5.8',
  [switch]$AllowParallelEditor
)
$Project = Resolve-Path (Join-Path $PSScriptRoot '..\..\Ashfall.uproject')
$args = @('AshfallEditor', 'Win64', 'Development', "-Project=$Project", '-WaitMutex')
if ($AllowParallelEditor) { $args += '-NoHotReloadFromIDE' }
& (Join-Path $EnginePath 'Engine\Build\BatchFiles\Build.bat') @args
exit $LASTEXITCODE
