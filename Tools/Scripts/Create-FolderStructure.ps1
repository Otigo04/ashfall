<#
.SYNOPSIS
  Legt die Ordnerstruktur aus docs/FOLDER_STRUCTURE.md an (leere Ordner bekommen .gitkeep).
.PARAMETER Scope
  M1  = nur die in M1 vorgesehenen Ordner (Standard)
  All = zusaetzlich die spaeteren Hauptordner
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Tools\Scripts\Create-FolderStructure.ps1 -WhatIf
#>
[CmdletBinding(SupportsShouldProcess = $true)]
param([ValidateSet('M1', 'All')][string]$Scope = 'M1')

$Root = Resolve-Path (Join-Path $PSScriptRoot '..\..')

$M1 = @(
  'Plugins',
  'Tools\Scripts',
  'ExternalAssets\Blender\Characters', 'ExternalAssets\Blender\Weapons', 'ExternalAssets\Blender\Environment',
  'ExternalAssets\Blender\Props', 'ExternalAssets\Blender\Zombies', 'ExternalAssets\Blender\Building',
  'ExternalAssets\Export',
  'ExternalAssets\AI_Raw\Meshes', 'ExternalAssets\AI_Raw\Concepts', 'ExternalAssets\AI_Raw\Textures',
  'ExternalAssets\Audio_Raw', 'ExternalAssets\Palettes', 'ExternalAssets\Reference',
  'docs\milestones', 'docs\testing', 'docs\audio', 'docs\assets',
  # Source (Framework/Quest/Net/World/Interaction duerfen leer existieren)
  'Source\Ashfall\Core', 'Source\Ashfall\Player', 'Source\Ashfall\Framework', 'Source\Ashfall\Survival',
  'Source\Ashfall\Inventory', 'Source\Ashfall\Combat', 'Source\Ashfall\AI', 'Source\Ashfall\Building',
  'Source\Ashfall\Quest', 'Source\Ashfall\Save', 'Source\Ashfall\Net', 'Source\Ashfall\World',
  'Source\Ashfall\Interaction', 'Source\Ashfall\UI',
  # Content (alle Top-Level-Ordner, leer mit .gitkeep)
  'Content\Ashfall\Common\Materials\Instances', 'Content\Ashfall\Common\Textures', 'Content\Ashfall\Common\MPC',
  'Content\Ashfall\Core', 'Content\Ashfall\Characters', 'Content\Ashfall\Zombies', 'Content\Ashfall\Survivors',
  'Content\Ashfall\Items', 'Content\Ashfall\Weapons', 'Content\Ashfall\Building', 'Content\Ashfall\Environment',
  'Content\Ashfall\Interaction', 'Content\Ashfall\Survival', 'Content\Ashfall\UI', 'Content\Ashfall\VFX',
  'Content\Ashfall\Audio', 'Content\Ashfall\Lighting', 'Content\Ashfall\Maps\Dev', 'Content\Ashfall\Data',
  'Content\Ashfall\_Dev'
)
$Later = @(
  'Content\Ashfall\Maps\Main', 'Content\Ashfall\Maps\Menu', 'Content\Ashfall\Maps\Interiors',
  'Tools\Blender', 'Tools\ACE-Step', 'docs\architecture', 'docs\decisions'
)
$Dirs = if ($Scope -eq 'All') { $M1 + $Later } else { $M1 }

foreach ($d in $Dirs) {
  $full = Join-Path $Root $d
  if (-not (Test-Path $full)) {
    if ($PSCmdlet.ShouldProcess($full, 'Create folder')) { New-Item -ItemType Directory -Path $full | Out-Null }
  }
  # .gitkeep nur in Ordnern ohne anderen Inhalt
  if (Test-Path $full) {
    $content = Get-ChildItem $full -Force | Where-Object { $_.Name -ne '.gitkeep' }
    $keep = Join-Path $full '.gitkeep'
    if (-not $content -and -not (Test-Path $keep)) {
      if ($PSCmdlet.ShouldProcess($keep, 'Create .gitkeep')) { New-Item -ItemType File -Path $keep | Out-Null }
    }
  }
}
Write-Host "Done ($Scope): $($Dirs.Count) folders checked."
