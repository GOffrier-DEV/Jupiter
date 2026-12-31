# Builds presence.xex into xbox\build with the installed XDK. BearSSL is fetched once. Usage: .\build.ps1 [-Out dir]
param([string]$Out)
$ErrorActionPreference = 'Stop'; $x = $env:XEDK; if (-not $x) { throw 'XEDK is not set: install the Xbox 360 SDK first.' }
$here = $PSScriptRoot; $build = Join-Path (Split-Path $here) 'xbox\build'; $out = if ($Out) { $Out } else { $build }; $work = Join-Path $build 'presence'; New-Item -ItemType Directory -Force $out, "$work\obj" | Out-Null
$bin = Join-Path $x 'bin\win32'; $env:PATH = "$bin;$env:PATH"; $env:INCLUDE = Join-Path $x 'include\xbox'; $env:LIB = Join-Path $x 'lib\xbox'
function Run($exe, $argv) { & (Join-Path $bin $exe) @argv | Where-Object { $_ -match 'error|warning' -and $_ -notmatch 'LNK4221' } | Out-Host; if ($LASTEXITCODE) { throw "$exe failed ($LASTEXITCODE)" } }
node (Join-Path $here 'fetch.mjs') $work; if ($LASTEXITCODE) { throw 'BearSSL could not be fetched' }; $bear = Join-Path $work 'bearssl'
$c = @('/nologo', '/c', '/O1', '/Oi', '/DNDEBUG', '/D_XBOX', '/Dinline=__inline', '/DBR_64=0', '/GF', '/Gy', '/GS-', "/I$bear\inc")
if (-not (Test-Path "$work\bear.lib")) {
  (Get-ChildItem "$bear\src" -Recurse -Filter *.c | ForEach-Object { '"' + $_.FullName + '"' }) | Set-Content "$work\bear.rsp" -Encoding ascii
  Run 'cl.exe' ($c + @('/O2', '/MP', '/W0', '/DBR_USE_UNIX_TIME=0', '/DBR_USE_WIN32_TIME=0', '/DBR_USE_URANDOM=0', '/DBR_USE_WIN32_RAND=0', "/I$bear\src", "/Fo$work\obj\", "@$work\bear.rsp")); Run 'lib.exe' @('/nologo', "/out:$work\bear.lib", "$work\obj\*.obj")
}
Run 'cl.exe' ($c + @('/W3', '/WX', '/GR-', "/Fo$work\plugin.obj", (Join-Path $here 'plugin.cpp')))
Run 'link.exe' @('/nologo', '/dll', "/MAP:$work\presence.map", '/PDBALTPATH:%_PDB%', '/XEX:NO', '/ENTRY:DllMain', '/NODEFAULTLIB', '/OPT:REF', '/OPT:ICF', '/ALIGN:128,4096', '/IGNORE:4089', "/OUT:$work\presence.exe", "$work\plugin.obj", "$work\bear.lib", 'xboxkrnl.lib', 'xapilib.lib', 'libcmt.lib')
# The C runtime is not set up in this module: what needs a thread's data, the heap or constructors must not get in (sprintf does)
$bad = Select-String -Path "$work\presence.map" -Pattern '_getptd|_errno\b|\bmalloc\b|\bcalloc\b|RtlAllocateHeap|TlsGetValue|TlsSetValue|\.CRT\$XC[B-Y]' | ForEach-Object { ($_.Line.Trim() -split '\s+')[1] }; if ($bad) { throw "needs the C runtime: $($bad -join ', ')" }
Run 'imagexex.exe' @('/nologo', "/config:$here\presence.xml", "/out:$out\presence.xex", "$work\presence.exe"); Get-Item "$out\presence.xex" | Select-Object Name, Length
