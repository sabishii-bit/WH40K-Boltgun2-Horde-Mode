# Install from an unpacked UE4SS release and a generated local mod. No downloads.
[CmdletBinding(SupportsShouldProcess)]
param(
    [string]$GameRoot = 'W:\Steam\steamapps\common\Boltgun2',
    [string]$Loader = (Join-Path $PSScriptRoot '..\build\ue4ss-release'),
    [string]$Output = (Join-Path $PSScriptRoot '..\build\generated')
)
. (Join-Path $PSScriptRoot 'Loader.ps1')
Assert-BoltgunStopped
$bin = Resolve-BoltgunWin64 $GameRoot
foreach ($name in 'ue4ss', 'dwmapi.dll', 'UE4SS.dll', 'UE4SS-settings.ini', 'Mods') {
    if (Test-Path -LiteralPath (Join-Path $bin $name)) {
        throw "Existing $name in $bin. Nothing changed. For a prior BoltgunHorde install, run Disable.ps1 first."
    }
}

$files = [ordered]@{
    'UE4SS.dll'                       = Join-Path $Loader 'ue4ss\UE4SS.dll'
    'UE4SS-settings.ini'              = Join-Path $Loader 'ue4ss\UE4SS-settings.ini'
    'LICENSE'                         = Join-Path $Loader 'ue4ss\LICENSE'
    'Mods\shared\UEHelpers\UEHelpers.lua' = Join-Path $Loader 'ue4ss\Mods\shared\UEHelpers\UEHelpers.lua'
    'Mods\BoltgunHorde\Scripts\main.lua' = Join-Path $Output 'BoltgunHorde\Scripts\main.lua'
    'Mods\BoltgunHorde\BoltgunMount.exe' = Join-Path $Output 'BoltgunHorde\BoltgunMount.exe'
    'Mods\BoltgunHorde\HordeReader.dll' = Join-Path $Output 'BoltgunHorde\HordeReader.dll'
    'Mods\BoltgunHorde\source.ini'        = Join-Path $Output 'BoltgunHorde\source.ini'
    'dwmapi.dll'                      = Join-Path $Loader 'dwmapi.dll'
}
$hashes = @{}
foreach ($name in $files.Keys) { $hashes[$name] = Get-BoltgunFileHash $files[$name] }
if ($hashes['UE4SS.dll'] -ne '1683F2F24E06AF25B309AEF22AE9D01B49C2FA0FD1604F2F83587ADEE4ED18FC' -or
    $hashes['dwmapi.dll'] -ne 'E051C3EAC03F01D9DA907E62EDF0CAB5E6C64109B9CD570248D15C85F4CEC06C') {
    throw 'Loader DLLs do not match the tested UE4SS release.'
}
if (Select-String -LiteralPath $files['UE4SS-settings.ini'] -Pattern '^\s*(ModsFolderPath|ControllingModsTxt)\s*=\s*\S' -Quiet) {
    throw 'Use the stock UE4SS settings without mod path overrides.'
}
if (-not $PSCmdlet.ShouldProcess($bin, 'Install UE4SS with only BoltgunHorde enabled')) { return }

# Build an inactive staging directory first. Enable the loader only after all files
# are present and verified. Incomplete staging directories are retained on error.
$stage = Join-Path $bin ("BoltgunHorde-staging-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
foreach ($name in $files.Keys) {
    $dest = Join-Path $stage $name
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest)) | Out-Null
    Copy-Item -LiteralPath $files[$name] -Destination $dest
    if ((Get-BoltgunFileHash $dest) -ne $hashes[$name]) { throw "Copy verification failed for $name" }
}
Set-Content -LiteralPath (Join-Path $stage 'Mods\mods.txt') -Value $ModList -Encoding ASCII
@{ Project = 'WarhammerBoltgunMount'; Revision = 1; Files = $hashes } |
    ConvertTo-Json -Depth 3 | Set-Content -LiteralPath (Join-Path $stage $MarkerName) -Encoding ASCII
Assert-BoltgunStopped
Rename-Item -LiteralPath $stage -NewName 'ue4ss'
$installed = Join-Path $bin 'ue4ss'
try {
    Move-Item -LiteralPath (Join-Path $installed 'dwmapi.dll') -Destination (Join-Path $bin 'dwmapi.dll')
} catch {
    Rename-Item -LiteralPath $installed -NewName ([IO.Path]::GetFileName($stage))
    throw
}
Write-Output "Installed BoltgunHorde in $bin"
