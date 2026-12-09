<#
.SYNOPSIS  Wrapper fuer gltfpack. Immer -noq, nie -c/-cc (UE-Importer unterstuetzt beides nicht).
.EXAMPLE   Optimize-Gltf.ps1 -In ExternalAssets\Export\in.glb -Out ExternalAssets\Export\out.glb
#>
param(
  [Parameter(Mandatory)][string]$In,
  [Parameter(Mandatory)][string]$Out,
  [string]$GltfPack = 'C:\Users\Otigo\Tools\meshoptimizer\bin\gltfpack.exe',
  [double]$SimplifyRatio = 0
)
$a = @('-i', $In, '-o', $Out, '-noq')
if ($SimplifyRatio -gt 0) { $a += @('-si', $SimplifyRatio) }
& $GltfPack @a
