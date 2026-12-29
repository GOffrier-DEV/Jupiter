# Installs the build on the console, starts it and prints its first messages. Takes its turn with the tests and never interrupts anything but Jupiter or the dashboard.
param([string[]]$Only = @('jupiter.xex'), [int]$Seconds = 25, [string]$Console = (Get-Content (Join-Path $PSScriptRoot '..\console.txt') -ErrorAction SilentlyContinue | Select-Object -First 1))
$ErrorActionPreference = 'Stop'; if (-not $Console) { throw 'Pass -Console <address of the console>, or write it into xbox\console.txt' }; $root = Split-Path $PSScriptRoot; $turn = New-Object Threading.Mutex $false, 'JupiterConsole'; $have = $false
try {
  try { $have = $turn.WaitOne(1000 * 60 * 10) } catch [Threading.AbandonedMutexException] { $have = $true }; if (-not $have) { throw 'the console is busy with tests' }
  $c = New-Object Net.Sockets.TcpClient; if (-not $c.BeginConnect($Console, 730, $null, $null).AsyncWaitHandle.WaitOne(4000)) { throw 'the console does not answer' }
  $r = New-Object IO.StreamReader $c.GetStream(); [void]$r.ReadLine(); $z = [Text.Encoding]::ASCII.GetBytes("xbeinfo running`r`n"); $c.GetStream().Write($z, 0, $z.Length); $now = ''; if ($r.ReadLine() -like '202*') { while (($l = $r.ReadLine()) -ne '.') { if ($l -match 'name="(.*)"') { $now = $Matches[1] } } }; $c.Close()
  if ($now -and $now -notmatch '\\Homebrew\\Jupiter\\|\\dash\.xex$') { throw "BUSY: $now is running and was left alone" }
  & (Join-Path $root 'deploy.ps1') -Console $Console -Only $Only
  $log = Join-Path $root 'build\installed.log'; $p = Start-Process (Join-Path $root 'build\watch.exe') -ArgumentList $Console, '"E:\Homebrew\Jupiter\jupiter.xex"', ($Seconds + 60) -RedirectStandardOutput $log -NoNewWindow -PassThru; $t = [Diagnostics.Stopwatch]::StartNew(); $began = -1
  while (-not $p.HasExited) { Start-Sleep -Milliseconds 500; if ($began -lt 0 -and (Select-String -Path $log -Pattern 'EDRAM tiles' -Quiet)) { $began = $t.Elapsed.TotalSeconds }; if ($began -ge 0 -and $t.Elapsed.TotalSeconds - $began -gt $Seconds) { & (Join-Path $root 'build\watch.exe') stop; [void]$p.WaitForExit(8000) } }
  Get-Content $log | Select-String 'EXCEPTION|FATAL|BREAK|caller|frame|EDRAM'
} finally { if ($have) { $turn.ReleaseMutex() } }
