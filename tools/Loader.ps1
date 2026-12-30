# Shared by Install.ps1 and Disable.ps1. All writes stay under the verified Win64 directory.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$MarkerName = 'WarhammerBoltgunMount.json'
$ModList = "BoltgunHorde : 1"

function Assert-BoltgunStopped {
    $running = Get-Process | Where-Object { $_.ProcessName -in 'Boltgun2', 'Boltgun2-Win64-Shipping' }
    if ($running) { throw 'Exit Boltgun 2 before changing the mod installation.' }
}

function Resolve-BoltgunWin64([string]$Root) {
    $dir = Get-Item -LiteralPath $Root -Force
    foreach ($part in 'Boltgun2', 'Binaries', 'Win64') {
        $dir = Get-Item -LiteralPath (Join-Path $dir.FullName $part) -Force
        if (-not $dir.PSIsContainer -or ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Expected a regular game directory at $($dir.FullName)"
        }
    }
    if (-not (Test-Path -LiteralPath (Join-Path $dir.FullName 'Boltgun2-Win64-Shipping.exe') -PathType Leaf)) {
        throw 'Expected the Boltgun 2 shipping executable below GameRoot\Boltgun2\Binaries\Win64.'
    }
    return $dir.FullName
}

function Get-BoltgunFileHash([string]$Path) {
    $item = Get-Item -LiteralPath $Path -Force
    if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or !$item.Length) {
        throw "Expected a nonempty regular file at $Path"
    }
    return (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash
}
