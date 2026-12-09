<#
.SYNOPSIS  Code-Check: sucht GetPlayerCharacter(0) / GetPlayerController(0) / GetPlayerPawn(0) in Source/.
  Exit-Code 1, wenn etwas gefunden wird.
#>
$Src = Resolve-Path (Join-Path $PSScriptRoot '..\..\Source')
$hits = Get-ChildItem $Src -Recurse -Include *.cpp, *.h |
  Select-String -Pattern 'GetPlayer(Character|Controller|Pawn)\s*\([^,)]*,\s*0\s*\)'
if ($hits) { $hits | ForEach-Object { "$($_.Path):$($_.LineNumber): $($_.Line.Trim())" }; exit 1 }
Write-Host 'OK: no GetPlayerX(0) found.'
