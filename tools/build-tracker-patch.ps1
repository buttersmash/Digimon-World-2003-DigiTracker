$ErrorActionPreference = 'Stop'
$pythonExe = Join-Path $PSScriptRoot 'python\python.exe'
if (-not (Test-Path -LiteralPath $pythonExe)) { $pythonExe = (Get-Command python.exe).Source }
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$out = Join-Path $root 'builds\tracker-patch'
$src = Join-Path $out 'source'
& $pythonExe "$PSScriptRoot\make-tracker-patch.py"
if ($LASTEXITCODE) { throw 'BPS generation failed.' }
$info = Get-Content -LiteralPath "$root\reports\tracker-patch.json" -Raw | ConvertFrom-Json
[void][IO.Directory]::CreateDirectory($src)
Copy-Item -LiteralPath "$PSScriptRoot\tracker-patcher\ApplyPatch.cs" -Destination $src
@"
internal static class ReleaseInfo
{
    public const string PatchFile = "$($info.file)";
    public const string Patch = "$($info.patch_sha256)";
    public const string Source = "$($info.source_sha256)";
    public const string Target = "$($info.target_sha256)";
    public const string OtherSectors = "$($info.target_except_video_sector_sha256)";
    public const long TargetBytes = $($info.target_bytes);
}
"@ | Set-Content -LiteralPath "$src\ReleaseInfo.cs" -Encoding ASCII
$compiler = "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
& $compiler /nologo /target:exe /platform:x64 /optimize+ /reference:System.Windows.Forms.dll "/out:$out\ApplyPatch.exe" "$src\ApplyPatch.cs" "$src\ReleaseInfo.cs"
if ($LASTEXITCODE) { throw 'Could not build the Windows patcher.' }
Copy-Item -LiteralPath "$root\licenses\ReGame-Labs.txt" -Destination "$src\ReGame-Labs-LICENSE.txt"
Copy-Item -LiteralPath "$root\LICENSE" -Destination "$out\LICENSE.txt"
Copy-Item -LiteralPath "$PSScriptRoot\tracker-patcher\README.txt" -Destination $out
Copy-Item -LiteralPath "$root\reports\tracker-patch.json" -Destination "$src\checksums.json"
$zip = Join-Path $root 'builds\DigiTracker-Windows.zip'
$files = @('ApplyPatch.exe', 'README.txt', 'LICENSE.txt', $info.file, 'source') | ForEach-Object { Join-Path $out $_ }
Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
Write-Output "Patch kit ready at $zip"
