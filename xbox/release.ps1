# Builds from nothing and packs what a console needs into build\Jupiter-<Version>.zip. Usage: .\release.ps1 -Version 1.1
param([Parameter(Mandatory)][string]$Version)
$ErrorActionPreference = 'Stop'; $root = Split-Path $PSScriptRoot; $out = Join-Path $PSScriptRoot 'build\release'; $pack = Join-Path $out 'pack\Jupiter'; $zip = Join-Path $PSScriptRoot "build\Jupiter-$Version.zip"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }; if (Test-Path $zip) { Remove-Item -Force $zip }
& (Join-Path $PSScriptRoot 'build.ps1') -Public -Out $out | Out-Null
New-Item -ItemType Directory -Force $pack | Out-Null; & (Join-Path $root 'presence\build.ps1') -Out $out | Out-Null; Copy-Item (Join-Path $out 'jupiter.xex'), (Join-Path $out 'presence.xex') $pack; & (Join-Path $root 'guide\build.ps1') -Out $out | Out-Null; Copy-Item (Join-Path $out 'guide.xex') $pack; Copy-Item -Recurse (Join-Path $PSScriptRoot 'media') $pack; Remove-Item (Join-Path $pack 'media\neon_*') -ErrorAction SilentlyContinue; Remove-Item (Join-Path $pack 'media\blades*.bin') -ErrorAction SilentlyContinue; Remove-Item -Recurse (Join-Path $pack 'media\guide') -ErrorAction SilentlyContinue   # Microsoft's: everyone makes these from their own copy, tools\blades.mjs
Copy-Item (Join-Path $root 'LICENSE'), (Join-Path $root 'COPYING.md') $pack; Copy-Item -Recurse (Join-Path $root 'licenses') $pack
$ff = Join-Path $root 'plugins\ffmpeg\build\pack\FFmpeg\build\FFmpeg'; if (Test-Path (Join-Path $ff 'FFmpeg.xex')) { New-Item -ItemType Directory -Force (Join-Path $pack 'plugins') | Out-Null; Copy-Item -Recurse $ff (Join-Path $pack 'plugins') } else { Write-Warning 'without the FFmpeg plugin: run plugins\ffmpeg\build.ps1 first' }
& (Join-Path $root 'plugins\navidrome\build.ps1') | Out-Null; New-Item -ItemType Directory -Force (Join-Path $pack 'plugins') | Out-Null; Copy-Item -Recurse (Join-Path $root 'plugins\navidrome\build\pack\Navidrome\build\Navidrome') (Join-Path $pack 'plugins')
# not Compress-Archive: it writes names with backslashes, which other systems unpack wrongly
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem; $base = (Split-Path $pack).Length + 1; $z = [IO.Compression.ZipFile]::Open($zip, 'Create')
try { foreach ($f in Get-ChildItem $pack -Recurse -File) { [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $f.FullName, $f.FullName.Substring($base).Replace('\', '/'), 'Optimal') } } finally { $z.Dispose() }
Get-Item $zip | Select-Object Name, Length; (Get-FileHash $zip -Algorithm SHA256).Hash
