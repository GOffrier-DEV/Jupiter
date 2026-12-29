# Builds a plugin: every .cpp in its folder becomes <folder>\build\<Name>\<Name>.xex, ready to copy into the folder plugins next to jupiter.xex.
# Usage: .\build-plugin.ps1 examples\Hello [-Console <address>] [-Folder E:\Homebrew\Jupiter] [-Libs xnet.lib,x.lib] [-Base 0x8B000000] [-Define A,B=1] [-Unoptimized]
# -Console copies it to a console running XBDM as well. Jupiter notices the new file and loads it again by itself, no restart needed.
param([Parameter(Mandatory)][string]$Plugin, [string]$Console, [string]$Folder = 'E:\Homebrew\Jupiter', [string[]]$Libs = @(), [string]$Base, [string[]]$Define = @(), [switch]$Unoptimized)
$ErrorActionPreference = 'Stop'; $x = $env:XEDK; if (-not $x) { throw 'XEDK is not set: install the Xbox 360 SDK first.' }
$src = (Resolve-Path $Plugin).Path; $name = Split-Path $src -Leaf; if ($name -notmatch '^[A-Za-z0-9_-]{1,32}$') { throw "The folder's name becomes the file's name: letters, digits, - and _, 32 at most" }
$out = Join-Path $src "build\$name"; $tmp = Join-Path $src 'build\obj'; New-Item -ItemType Directory -Force $out, $tmp | Out-Null
$bin = Join-Path $x 'bin\win32'; $env:PATH = "$bin;$env:PATH"; $env:INCLUDE = Join-Path $x 'include\xbox'; $env:LIB = Join-Path $x 'lib\xbox'
function Run($exe, $argv) { & (Join-Path $bin $exe) @argv | Out-Host; if ($LASTEXITCODE) { throw "$exe failed ($LASTEXITCODE)" } }
$files = @(Get-ChildItem $src -Filter *.cpp | ForEach-Object FullName); if (-not $files) { throw "No .cpp files in $src" }
# The console loads a module only at the address it was linked for, and only when nothing else is there. So every plugin is linked for two addresses taken from its name,
# Name.xex and Name.alt.xex, and Jupiter takes the one that is free. -Base: one address of your choice and no second file, for very large plugins
function Place($salt) { $h = [uint32]5381; foreach ($c in ($name.ToLowerInvariant() + $salt).ToCharArray()) { $h = [uint32](([uint64]$h * 33 + [int]$c) -band 0xFFFFFFFFL) }; '0x{0:X8}' -f (0x84000000L + 0x10000L * ($h % 1536)) }
$places = @(if ($Base) { , @($Base, "$name.xex") } else { @((Place '#2'), "$name.alt.xex"), @((Place ''), "$name.xex") })
Set-Content "$tmp\plugin.def" "LIBRARY `"$name.dll`"`r`nEXPORTS`r`n    JupiterPluginEntry @1 NONAME" -Encoding ascii
$opt = if ($Unoptimized) { '/Od', '/MTd', '/D_DEBUG' } else { '/Ox', '/MT', '/DNDEBUG' }; $lib = if ($Unoptimized) { 'xapilibd.lib' } else { 'xapilib.lib' }
Get-ChildItem $tmp -Filter *.obj | Remove-Item
Run 'cl.exe' (@('/nologo', '/c', '/W3', '/WX', '/GR-', '/Zi', '/D_XBOX', '/DXBOX', "/I$PSScriptRoot", "/Fo$tmp\", "/Fd$tmp\$name.pdb") + $opt + @(($Define -join ',') -split ',' | Where-Object { $_ } | ForEach-Object { "/D$_" }) + $files)
Get-ChildItem $out -Filter *.xex | Remove-Item
foreach ($q in $places) {
  $at, $file = $q
  Set-Content "$tmp\xex.xml" "<?xml version=`"1.0`"?><xex><format><compressed/></format><mediatypes><default/><allpackages/></mediatypes><baseaddr addr=`"$at`"/></xex>" -Encoding ascii
  Run 'link.exe' (@('/nologo', '/DLL', '/DEBUG', '/XEX:NO', '/OPT:REF', '/OPT:ICF', '/ENTRY:_DllMainCRTStartup', "/BASE:$at", "/DEF:$tmp\plugin.def", "/PDBALTPATH:$name.pdb", "/PDB:$tmp\$name.pdb", "/MAP:$tmp\$name.map", "/IMPLIB:$tmp\$name.lib", "/OUT:$tmp\$name.dll") + @(Get-ChildItem $tmp -Filter *.obj | ForEach-Object FullName) + @(($Libs -join ',') -split ',' | Where-Object { $_ }) + $lib + 'xboxkrnl.lib')
  Run 'imagexex.exe' @('/nologo', "/CONFIG:$tmp\xex.xml", "/OUT:$out\$file", "$tmp\$name.dll")
}
# Files go through the console's own functions, CreateFile, ReadFile and WriteFile, or jupiter::read and write. The C library's are slower, keep buffers of their own and know nothing of the drives
$stdio = @(Select-String -Path "$tmp\$name.map" -Pattern '^\s*\d{4}:[0-9a-f]{8}\s+(_?fopen|_?fopen_s|_?freopen|_?wfopen|_?fsopen|_?open|_?wopen|_?sopen|_?sopen_s|_?fdopen|_?creat)\s' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique)
if ($stdio) { Get-ChildItem $out -Filter *.xex | Remove-Item; throw "Uses the C library for files: $($stdio -join ', '). Use CreateFile, ReadFile and WriteFile, or jupiter::read and jupiter::write" }
foreach ($extra in 'LICENSE.txt', 'data') { $p = Join-Path $src $extra; if (Test-Path $p) { Copy-Item -Recurse -Force $p $out } }   # data: files the plugin reads, from jupiter::folder()
if (-not (Test-Path "$src\LICENSE.txt")) { Write-Host 'Note: there is no LICENSE.txt with the full text of the licence. Add one before you give the plugin to others.' }
'{0}  {1:N0} bytes at {2}' -f "$out\$name.xex", (Get-Item "$out\$name.xex").Length, (($places | ForEach-Object { $_[0] }) -join ' or ')
if ($Console) {
  $c = New-Object Net.Sockets.TcpClient; if (-not $c.BeginConnect($Console, 730, $null, $null).AsyncWaitHandle.WaitOne(3000) -or -not $c.Connected) { throw "No debug monitor answering at $Console" }
  $s = $c.GetStream(); $s.ReadTimeout = 30000
  function Line { $b = New-Object Text.StringBuilder; while (($k = $s.ReadByte()) -ge 0 -and $k -ne 10) { if ($k -ne 13) { [void]$b.Append([char]$k) } }; $b.ToString() }
  function Ask($t) { $z = [Text.Encoding]::ASCII.GetBytes("$t`r`n"); $s.Write($z, 0, $z.Length); Line }
  [void](Line); $to = "$Folder\plugins"; [void](Ask "mkdir name=`"$to`""); [void](Ask "mkdir name=`"$to\$name`"")
  Get-ChildItem $out -Recurse -Directory | ForEach-Object { [void](Ask ('mkdir name="{0}"' -f ("$to\$name" + $_.FullName.Substring($out.Length)))) }
  foreach ($f in Get-ChildItem $out -Recurse -File | Sort-Object { $_.Name -eq "$name.xex" }) {   # $name.xex last: that is the file Jupiter watches
    $t = "$to\$name" + $f.FullName.Substring($out.Length); $d = [IO.File]::ReadAllBytes($f.FullName); $a = Ask ('sendfile name="{0}" length=0x{1:x}' -f $t, $d.Length); if ($a -notmatch '^204') { throw "$t refused: $a" }; $s.Write($d, 0, $d.Length); $a = Line; if ($a -notmatch '^200') { throw "$t failed: $a" }; "sent $t" }
  [void](Ask 'bye'); $c.Close()
}
