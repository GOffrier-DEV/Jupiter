# Builds guide.xex into xbox\build with the installed XDK. Usage: .\build.ps1 [-Out dir] [-Trace]     -Trace: every message to the old programs goes to the debug output
param([string]$Out, [switch]$Trace)
$ErrorActionPreference = 'Stop'; $x = $env:XEDK; if (-not $x) { throw 'XEDK is not set: install the Xbox 360 SDK first.' }
$here = $PSScriptRoot; $build = Join-Path (Split-Path $here) 'xbox\build'; $out = if ($Out) { $Out } else { $build }; $work = Join-Path $build 'guide'; New-Item -ItemType Directory -Force $out, $work | Out-Null
$bin = Join-Path $x 'bin\win32'; $env:PATH = "$bin;$env:PATH"; $env:INCLUDE = Join-Path $x 'include\xbox'; $env:LIB = Join-Path $x 'lib\xbox'
function Run($exe, $argv) { & (Join-Path $bin $exe) @argv | Where-Object { $_ -match 'error|warning' } | Out-Host; if ($LASTEXITCODE) { throw "$exe failed ($LASTEXITCODE)" } }
$c = @('/nologo', '/c', '/O1', '/Oi', '/DNDEBUG', '/D_XBOX', '/GS-', '/GR-', '/W3', "/Fo$work\guide.obj"); if ($Trace) { $c += '/DTRACE' }
Run 'cl.exe' ($c + (Join-Path $here 'guide.cpp'))
Run 'link.exe' @('/nologo', '/dll', '/XEX:NO', '/ENTRY:DllMain', '/NODEFAULTLIB', '/OPT:REF', '/ALIGN:128,4096', '/IGNORE:4089', "/OUT:$work\guide.exe", "$work\guide.obj", 'xgraphics.lib', 'd3d9.lib', 'xboxkrnl.lib', 'xapilib.lib', 'libcmt.lib')
Run 'imagexex.exe' @('/nologo', "/config:$here\guide.xml", "/out:$out\guide.xex", "$work\guide.exe"); Get-Item "$out\guide.xex" | Select-Object Name, Length
