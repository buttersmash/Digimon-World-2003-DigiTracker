$ErrorActionPreference = 'Stop'
$pythonExe = Join-Path $PSScriptRoot 'python\python.exe'
if (-not (Test-Path -LiteralPath $pythonExe)) { $pythonExe = (Get-Command python.exe).Source }
$workspace = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
Push-Location -LiteralPath $workspace
try {
    $linuxRoot = (& wsl -d Ubuntu --exec wslpath -a -u $workspace).Trim()
    if ($LASTEXITCODE -ne 0) { throw 'Cannot access this workspace from Ubuntu.' }
    & wsl -d Ubuntu --exec sh "$linuxRoot/tools/build-source.sh" -s -j12 build/eu/AAA/PRO/STGDGLAB.PRO build/eu/AAA/PRO/FIELDSTG.PRO build/eu/AAA/PRO/STSTATUS.PRO
    if ($LASTEXITCODE -ne 0) { throw 'Game build failed.' }
    & $pythonExe -X utf8 "$workspace/tools/prepare-tracker-disc.py"
    if ($LASTEXITCODE -ne 0) { throw 'Disc layout preparation failed.' }
    & wsl -d Ubuntu --exec sh "$linuxRoot/tools/build-source.sh" -s -j12
    if ($LASTEXITCODE -ne 0) { throw 'Runtime file-table rebuild failed.' }
    & $pythonExe -X utf8 "$workspace/tools/package-tracker.py"
    if ($LASTEXITCODE -ne 0) { throw 'Disc packaging or validation failed.' }
    Write-Output 'DigiTracker BIN/CUE build completed. Open the .cue file in builds/patched.'
} finally {
    Pop-Location
}
