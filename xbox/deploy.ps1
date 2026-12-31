# Copies the build to a console running the XBDM debug monitor and reads every file back to verify it.
# Never launches or reboots anything. Usage: .\deploy.ps1 [-Console <address>] [-Folder 'E:\Homebrew\Jupiter']
param([string]$Console = (Get-Content (Join-Path $PSScriptRoot 'console.txt') -ErrorAction SilentlyContinue | Select-Object -First 1), [string]$Folder = 'E:\Homebrew\Jupiter', [string[]]$Only = @())   # -Only name,name sends just those files; bench.xex and shots.xex are sent only when named
$Only = @($Only -join "," -split "," | Where-Object { $_ }); $ErrorActionPreference = 'Stop'; if (-not $Console) { throw 'Pass -Console <address of the console>, or write it into xbox\console.txt' }; $out = Join-Path $PSScriptRoot 'build'
$c = New-Object Net.Sockets.TcpClient; if (-not $c.BeginConnect($Console, 730, $null, $null).AsyncWaitHandle.WaitOne(3000) -or -not $c.Connected) { throw "No debug monitor answering at $Console" }
$s = $c.GetStream(); $s.ReadTimeout = 30000; $s.WriteTimeout = 30000
function Line { $b = New-Object Collections.Generic.List[byte]; while ($true) { $x = $s.ReadByte(); if ($x -lt 0 -or $x -eq 10) { break }; if ($x -ne 13) { $b.Add([byte]$x) } }; [Text.Encoding]::ASCII.GetString($b.ToArray()) }
function Ask($t) { $z = [Text.Encoding]::ASCII.GetBytes("$t`r`n"); $s.Write($z, 0, $z.Length); Line }
function Take($n) { $buf = New-Object byte[] $n; $g = 0; while ($g -lt $n) { $k = $s.Read($buf, $g, $n - $g); if ($k -le 0) { throw 'connection dropped' }; $g += $k }; , $buf }
$sha = [Security.Cryptography.SHA256]::Create(); [void](Line)
[void](Ask "mkdir name=`"$Folder`""); [void](Ask "mkdir name=`"$Folder\media`""); [void](Ask "mkdir name=`"$Folder\media\fonts`""); [void](Ask "mkdir name=`"$Folder\media\guide`"")          # already existing is fine
$files = @((Join-Path $out 'jupiter.xex'), (Join-Path $out 'presence.xex'), (Join-Path $out 'guide.xex')) + (Get-ChildItem (Join-Path $out 'media') -File -Recurse | ForEach-Object FullName)
if ($Only) { $files = @($files + (Join-Path $out 'bench.xex') + (Join-Path $out 'shots.xex') | Where-Object { (Split-Path $_ -Leaf) -in $Only -and (Test-Path $_) }); foreach ($n in $Only) { if ($n -notin ($files | Split-Path -Leaf)) { throw "$n is not in the build" } } }
foreach ($f in $files) {
  $d = [IO.File]::ReadAllBytes($f); $t = $Folder + $f.Substring($out.Length)
  $a = Ask ('sendfile name="{0}" length=0x{1:x}' -f $t, $d.Length); if ($a -notmatch '^204') { throw "$t refused: $a" }
  $s.Write($d, 0, $d.Length); $a = Line; if ($a -notmatch '^200') { throw "$t failed: $a" }
  $a = Ask "getfile name=`"$t`""; if ($a -notmatch '^203') { throw "$t cannot be read back: $a" }
  $back = Take ([BitConverter]::ToUInt32((Take 4), 0))
  if ([BitConverter]::ToString($sha.ComputeHash($d)) -ne [BitConverter]::ToString($sha.ComputeHash($back))) { throw "$t differs after transfer" }
  '{0,-46} {1,9:N0} bytes  verified' -f $t, $d.Length
}
[void](Ask 'bye'); $c.Close()
