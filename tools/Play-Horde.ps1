# Use the standard Steam client, with a save root just for Horde runs.
[CmdletBinding()]
param(
    [string]$Steam = 'W:\Steam\steam.exe',
    [string]$Profile = (Join-Path $env:LOCALAPPDATA 'BoltgunHorde'),
    [switch]$Windowed
)
. (Join-Path $PSScriptRoot 'Loader.ps1')
Assert-BoltgunStopped
if (!(Test-Path -LiteralPath $Steam -PathType Leaf)) { throw "Steam not found at $Steam" }
$profileRoot = [System.IO.Path]::GetFullPath($Profile)
if ($profileRoot.Contains('"')) { throw 'Unsupported profile path.' }
[System.IO.Directory]::CreateDirectory($profileRoot) | Out-Null
$launch = '-applaunch 3115160 -UserDir="' + $profileRoot + '"'
if ($Windowed) { $launch += ' -windowed -ResX=1280 -ResY=720' }
Start-Process -FilePath $Steam -ArgumentList $launch -WindowStyle Hidden
