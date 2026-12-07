# ReContracts - installer (Windows PowerShell 5.1+).
# Copies the mod (dinput8.dll, the EAX DLLs, the configuration tool, a first ReContracts.ini) next to the user's own
# HitmanContracts.exe; -Uninstall takes it out again. The game's own files are never copied or changed.
# Usage: powershell -ExecutionPolicy Bypass -File .\install-windows.ps1 [-GameDir DIR] [-Uninstall] [-DryRun]
[CmdletBinding()]
param(
    [string]$GameDir,
    [switch]$Uninstall,
    [switch]$DryRun
)
$ErrorActionPreference = 'Stop'

function Fail([string]$message) { Write-Host "error: $message" -ForegroundColor Red; exit 1 }
function Say([string]$message) { Write-Host $message }
function Run([scriptblock]$action, [string]$what) { if ($DryRun) { Say "would: $what" } else { & $action } }

function Get-PETimeStamp([string]$path) {
    try {
        $stream = [System.IO.File]::OpenRead($path)
        try {
            $reader = New-Object System.IO.BinaryReader($stream)
            $stream.Position = 0x3c
            $pe = $reader.ReadInt32()
            $stream.Position = $pe + 8
            return $reader.ReadUInt32()
        } finally { $stream.Dispose() }
    } catch { return 0 }
}

if (-not $GameDir) {
    $candidates = @(
        'C:\GOG Games\Hitman Contracts',
        'C:\Program Files (x86)\GOG Galaxy\Games\Hitman Contracts',
        'C:\Games\Hitman Contracts',
        (Join-Path $env:ProgramFiles 'GOG.com\Hitman Contracts')
    )
    $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    if ($steam) {
        $folders = Join-Path $steam 'steamapps\libraryfolders.vdf'
        if (Test-Path $folders) {
            foreach ($line in Get-Content $folders) {
                if ($line -match '"path"\s+"([^"]+)"') {
                    $candidates += (Join-Path $matches[1] 'steamapps\common\Hitman Contracts')
                }
            }
        }
        $candidates += (Join-Path $steam 'steamapps\common\Hitman Contracts')
    }
    # (the first folder with the supported GOG build; else the first with any HitmanContracts.exe, warned about below)
    $found = @($candidates | Where-Object { Test-Path (Join-Path $_ 'HitmanContracts.exe') })
    $GameDir = $found | Where-Object { (Get-PETimeStamp (Join-Path $_ 'HitmanContracts.exe')) -eq 0x4091141b } | Select-Object -First 1
    if (-not $GameDir) { $GameDir = $found | Select-Object -First 1 }
}
if (-not $GameDir -or -not (Test-Path (Join-Path $GameDir 'HitmanContracts.exe'))) {
    Fail "HitmanContracts.exe not found. Pass -GameDir 'D:\Games\Hitman Contracts'."
}
$GameDir = (Resolve-Path $GameDir).Path
$files = @('dinput8.dll', 'dsoal.dll', 'dsoal-aldrv.dll', 'ReContractsConfig.exe', 'ReContractsSettings.exe')

if ($Uninstall) {
    foreach ($file in $files) {
        $target = Join-Path $GameDir $file
        if (Test-Path $target) { Run { Remove-Item $target } "remove $target" }
        $kept = "$target.before-mod"
        if (Test-Path $kept) { Run { Move-Item $kept $target } "restore $target from $kept" }
    }
    Say 'The mod is removed. ReContracts.ini, ReContracts.log and Screenshots\ were kept beside the game.'
    exit 0
}

foreach ($file in $files) {
    if (-not (Test-Path (Join-Path $PSScriptRoot $file))) { Fail "$file missing beside the installer - unpack the whole package." }
}
$timestamp = Get-PETimeStamp (Join-Path $GameDir 'HitmanContracts.exe')
if ($timestamp -ne 0x4091141b) {
    Write-Warning ("HitmanContracts.exe has PE timestamp 0x{0:x8}, not the supported GOG build 0x4091141b." -f $timestamp)
    Write-Warning 'The mod stays off with another build (the game then runs unchanged). The Steam release is another'
    Write-Warning 'build and is not supported; pass -GameDir with the GOG installation.'
}

Say "game: $GameDir"
# An installed ReContracts (its dinput8.dll names itself in the log line "ReContracts mod: ..."): an update, the old
# files are replaced, not kept. Otherwise a file of another mod (a foreign dinput8.dll) is kept once, for -Uninstall;
# ReContracts*.exe are always ours.
$dinput = Join-Path $GameDir 'dinput8.dll'
$update = (Test-Path $dinput) -and [System.Text.Encoding]::ASCII.GetString([System.IO.File]::ReadAllBytes($dinput)).Contains('ReContracts mod:')
if ($update) { Say 'updating the installed ReContracts' }
foreach ($file in $files) {
    $target = Join-Path $GameDir $file
    if (-not $update -and $file -notlike 'ReContracts*' -and (Test-Path $target) -and -not (Test-Path "$target.before-mod") -and
        (Get-FileHash $target).Hash -ne (Get-FileHash (Join-Path $PSScriptRoot $file)).Hash) {
        Run { Copy-Item $target "$target.before-mod" } "keep the existing $file as $file.before-mod"
    }
    Run { Copy-Item (Join-Path $PSScriptRoot $file) $target -Force } "copy $file"
}
$ini = Join-Path $GameDir 'ReContracts.ini'
if (-not (Test-Path $ini)) {
    Run { Copy-Item (Join-Path $PSScriptRoot 'ReContracts.ini') $ini } 'write ReContracts.ini (first-start settings)'
} else {
    Say 'ReContracts.ini exists: kept as it is'
}

if ($DryRun) { Say 'dry run: nothing was changed'; exit 0 }
Say ''
Say 'The mod is installed. Start the game as usual (GOG Galaxy, Steam or HitmanContracts.exe).'
Say "ReContracts.log beside the game shows 'ReContracts mod: N hooks, M patches in place' after the start."
Say "Settings: ReContractsSettings.exe beside the game, or $ini (ReContractsConfig.exe --list shows every key)."
