# Preserve every installed file, log and setting in a unique inactive directory.
[CmdletBinding(SupportsShouldProcess)]
param([string]$GameRoot = 'W:\Steam\steamapps\common\Boltgun2')
. (Join-Path $PSScriptRoot 'Loader.ps1')
Assert-BoltgunStopped
$bin = Resolve-BoltgunWin64 $GameRoot
$installed = Join-Path $bin 'ue4ss'
$dll = Join-Path $bin 'dwmapi.dll'
$marker = Join-Path $installed $MarkerName
$mods = Join-Path $installed 'Mods'
foreach ($path in $installed, $mods, $marker) {
    if ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "Refusing to move a linked installation at $path"
    }
}
$owner = Get-Content -LiteralPath $marker -Raw | ConvertFrom-Json
if ($owner.Project -ne 'WarhammerBoltgunMount' -or $owner.Revision -ne 1 -or
    $owner.Files.'dwmapi.dll' -ne (Get-BoltgunFileHash $dll) -or
    $owner.Files.'UE4SS.dll' -ne (Get-BoltgunFileHash (Join-Path $installed 'UE4SS.dll'))) {
    throw 'This loader is unrecognized or has changed. Nothing moved.'
}
$extra = Get-ChildItem -LiteralPath $mods -Directory -Force |
    Where-Object { $_.Name -notin 'shared', 'BoltgunHorde' }
if ($extra -or (Get-Content -LiteralPath (Join-Path $mods 'mods.txt') -Raw).Trim() -ne $ModList) {
    throw 'Other mods or a custom mod list were detected. Nothing moved.'
}
$backup = Join-Path $bin ("BoltgunHorde-disabled-" + [guid]::NewGuid().ToString('N'))
if (-not $PSCmdlet.ShouldProcess($bin, "Disable BoltgunHorde by moving the loader to $backup")) { return }
New-Item -ItemType Directory -Path $backup | Out-Null
Assert-BoltgunStopped
Move-Item -LiteralPath $dll -Destination (Join-Path $backup 'dwmapi.dll')
try {
    Move-Item -LiteralPath $installed -Destination (Join-Path $backup 'ue4ss')
} catch {
    Move-Item -LiteralPath (Join-Path $backup 'dwmapi.dll') -Destination $dll
    throw
}
Write-Output "Disabled BoltgunHorde. Preserved installation in $backup"
