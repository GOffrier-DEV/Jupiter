# presence.xex by itself in Xenia, see xenia.cpp. First: .\build.ps1   Usage: .\xenia.ps1 -Xenia C:\path\xenia_canary.exe [-Module ..\xbox\build\presence.xex]
param([Parameter(Mandatory)][string]$Xenia, [string]$Module, [int]$Seconds = 50)
$ErrorActionPreference = 'Stop'; $x = $env:XEDK; $here = $PSScriptRoot; $build = Join-Path (Split-Path $here) 'xbox\build'; if (-not $Module) { $Module = "$build\presence.xex" }
$out = "$build\presence\xenia"; New-Item -ItemType Directory -Force $out | Out-Null; $bin = Join-Path $x 'bin\win32'; $env:PATH = "$bin;$env:PATH"; $env:INCLUDE = Join-Path $x 'include\xbox'; $env:LIB = Join-Path $x 'lib\xbox'
function Run($exe, $argv) { & (Join-Path $bin $exe) @argv | Where-Object { $_ -match 'error|warning' } | Out-Host; if ($LASTEXITCODE) { throw "$exe failed ($LASTEXITCODE)" } }
Run 'cl.exe' @('/nologo', '/c', '/O1', '/MT', '/D_XBOX', "/Fo$out\test.obj", "$here\xenia.cpp"); Run 'link.exe' @('/nologo', '/XEX:NO', "/OUT:$out\test.exe", "$out\test.obj", 'xboxkrnl.lib', 'xapilib.lib', 'libcmt.lib')
Run 'imagexex.exe' @('/nologo', '/TITLEID:0xFFFE07D2', "/OUT:$out\test.xex", "$out\test.exe"); Copy-Item $Module "$out\presence.xex" -Force; $log = "$out\test.log"; Remove-Item $log, "$out\presence.log" -ErrorAction SilentlyContinue
$p = Start-Process $Xenia -PassThru -WindowStyle Minimized -WorkingDirectory (Split-Path $Xenia) -ArgumentList @("`"$out\test.xex`"", '--gpu=null', '--apu=nop', '--hid=nop', '--discord=false', '--headless=true', "`"--log_file=$log`"", '--log_level=3', '--flush_log=true', '--mount_cache=true')
$end = (Get-Date).AddSeconds($Seconds); do { Start-Sleep -Milliseconds 500; $text = if (Test-Path $log) { $f = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader $f; $r.ReadToEnd(); $r.Close() } else { '' } } while ((Get-Date) -lt $end -and -not $p.HasExited -and $text -notmatch 'PRESENCE done')
if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }; [regex]::Matches($text, 'PRESENCE (?!%)[^\r\n]*') | ForEach-Object { $_.Value }
if ($text -notmatch 'PRESENCE done, 0 bad') { 'FAILED'; exit 1 }; 'all good'
