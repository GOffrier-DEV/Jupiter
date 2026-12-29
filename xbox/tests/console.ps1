# Builds a test version, runs it on the console and prints its debug text. Waits its turn: only one test uses the console at a time.
# Usage: .\tests\console.ps1 -Name profile -Define TEST_DUMP=3 -Seconds 25 [-Media media\x.bin] [-Shots 2] [-Until 'DUMP done']
# The console needs about 35 s to switch programs; -Seconds counts from the moment ours starts. Pictures arrive as build\shots\<Name>N.png.
param([Parameter(Mandatory)][string]$Name, [string[]]$Define = @(), [int]$Seconds = 20, [string[]]$Media = @(), [int]$Shots = 0, [string]$Until = '', [string]$Console = (Get-Content (Join-Path $PSScriptRoot '..\console.txt') -ErrorAction SilentlyContinue | Select-Object -First 1), [string]$Watch = '')
$ErrorActionPreference = 'Stop'; if (-not $Console) { throw 'Pass -Console <address of the console>, or write it into xbox\console.txt' }; $root = Split-Path $PSScriptRoot; $out = Join-Path $root "build\t"; if (-not $Watch) { $Watch = Join-Path $root 'build\watch.exe' }
& (Join-Path $root 'build.ps1') -Out $out -Define $Define | Select-String 'error|warning C|warning X'; if (-not (Test-Path "$out\jupiter.xex")) { throw 'build failed' }
$base = 'E:\Homebrew\Jupiter'; $title = "$base\t_$Name.xex"; $log = Join-Path $root "build\$Name.log"; $sha = [Security.Cryptography.SHA256]::Create()
function Open-Monitor { $c = New-Object Net.Sockets.TcpClient; if (-not $c.BeginConnect($Console, 730, $null, $null).AsyncWaitHandle.WaitOne(4000) -or -not $c.Connected) { throw 'The console does not answer.' }; $s = $c.GetStream(); $s.ReadTimeout = 30000; $script:tcp = $c; $script:s = $s; [void](Read-Reply) }
function Read-Reply { $b = New-Object Text.StringBuilder; while (($x = $script:s.ReadByte()) -ge 0 -and $x -ne 10) { if ($x -ne 13) { [void]$b.Append([char]$x) } }; $b.ToString() }
function Send-Command($t) { $z = [Text.Encoding]::ASCII.GetBytes("$t`r`n"); $script:s.Write($z, 0, $z.Length); Read-Reply }
function Send-File($from, $to) { $d = [IO.File]::ReadAllBytes($from); $a = Send-Command ('sendfile name="{0}" length=0x{1:x}' -f $to, $d.Length); if ($a -notmatch '^204') { throw "$to refused: $a" }; $script:s.Write($d, 0, $d.Length); $a = Read-Reply; if ($a -notmatch '^200') { throw "$to failed: $a" } }
function Get-Running { [void](Send-Command 'xbeinfo running'); $n = ''; while (($l = Read-Reply) -ne '.') { if ($l -match 'name="(.*)"') { $n = $Matches[1] } }; $n }
function Get-File($from, $to) { $a = Send-Command "getfile name=`"$from`""; if ($a -notmatch '^203') { return $false }; $h = New-Object byte[] 4; [void]$script:s.Read($h, 0, 4); $n = [BitConverter]::ToInt32($h, 0); $d = New-Object byte[] $n; $g = 0; while ($g -lt $n) { $k = $script:s.Read($d, $g, $n - $g); if ($k -le 0) { throw 'connection dropped' }; $g += $k }; [IO.File]::WriteAllBytes($to, $d); $true }
$turn = New-Object Threading.Mutex $false, 'JupiterConsole'; $have = $false
try {
  try { $have = $turn.WaitOne(1000 * 60 * 25) } catch [Threading.AbandonedMutexException] { $have = $true }; if (-not $have) { throw 'waited 25 minutes for the console' }
  # the user plays on this console: never take it away from a game or another project
  for ($n = 0; ; $n++) { Open-Monitor; $now = Get-Running; if (-not $now -or $now -match '\\Homebrew\\Jupiter\\|\\dash\.xex$') { break }; $script:tcp.Close(); if ($n -ge 40) { throw "BUSY: the console is running something else and was left alone. Carry on without it, try again later." }; Start-Sleep 15 }
  Send-File "$out\jupiter.xex" $title; foreach ($m in $Media) { Send-File (Join-Path $root $m) "$base\media\$(Split-Path $m -Leaf)" }; for ($i = 0; $i -lt $Shots; $i++) { [void](Send-Command "delete name=`"$base\shot$i.bin`"") }; $script:tcp.Close()
  Remove-Item $log -ErrorAction SilentlyContinue; $p = Start-Process $Watch -ArgumentList $Console, "`"$title`"", ($Seconds + 90) -RedirectStandardOutput $log -NoNewWindow -PassThru; $t = [Diagnostics.Stopwatch]::StartNew(); $began = -1
  while (-not $p.HasExited) {
    Start-Sleep -Milliseconds 400; $x = try { $f = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader $f; $r.ReadToEnd(); $r.Close() } catch { '' }
    if ($began -lt 0 -and $x -match 'EDRAM tiles') { $began = $t.Elapsed.TotalSeconds }; if ($began -ge 0 -and $t.Elapsed.TotalSeconds - $began -gt $Seconds) { break }; if ($Until -and $x -match $Until) { Start-Sleep 1; break }
  }
  if (-not $p.HasExited) { & $Watch stop; if (-not $p.WaitForExit(8000)) { Write-Host 'watch.exe does not end; leave it alone, do not kill it' } }
  Open-Monitor; if ($Shots) { New-Item -ItemType Directory -Force "$root\build\shots" | Out-Null }
  for ($i = 0; $i -lt $Shots; $i++) { $b = "$root\build\shots\$Name$i.bin"; if (Get-File "$base\shot$i.bin" $b) { & node "$root\tools\shot.mjs" $b "$root\build\shots\$Name$i.png"; Remove-Item $b; "picture build\shots\$Name$i.png" } else { "no picture $i" } }
  [void](Send-Command "delete name=`"$title`""); $script:tcp.Close()
} finally { if ($have) { $turn.ReleaseMutex() } }
Get-Content $log | Where-Object { $_.Trim() -and $_ -notmatch 'module |rtkxenon' }
