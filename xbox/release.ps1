# Builds from nothing and packs what a console needs into build\Jupiter-<Version>.zip. Usage: .\release.ps1 -Version 1.0
param([Parameter(Mandatory)][string]$Version)
$ErrorActionPreference = 'Stop'; $root = Split-Path $PSScriptRoot; $out = Join-Path $PSScriptRoot 'build\release'; $pack = Join-Path $out 'pack\Jupiter'; $zip = Join-Path $PSScriptRoot "build\Jupiter-$Version.zip"
if (Test-Path $out) { Remove-Item -Recurse -Force $out }; if (Test-Path $zip) { Remove-Item -Force $zip }
& (Join-Path $PSScriptRoot 'build.ps1') -Out $out | Out-Null
New-Item -ItemType Directory -Force $pack | Out-Null; Copy-Item (Join-Path $out 'jupiter.xex') $pack; Copy-Item -Recurse (Join-Path $PSScriptRoot 'media') $pack
Copy-Item (Join-Path $root 'LICENSE'), (Join-Path $root 'COPYING.md') $pack; Copy-Item -Recurse (Join-Path $root 'licenses') $pack
# not Compress-Archive: it writes names with backslashes, which other systems unpack wrongly
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem; $base = (Split-Path $pack).Length + 1; $z = [IO.Compression.ZipFile]::Open($zip, 'Create')
try { foreach ($f in Get-ChildItem $pack -Recurse -File) { [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($z, $f.FullName, $f.FullName.Substring($base).Replace('\', '/'), 'Optimal') } } finally { $z.Dispose() }
Get-Item $zip | Select-Object Name, Length; (Get-FileHash $zip -Algorithm SHA256).Hash
