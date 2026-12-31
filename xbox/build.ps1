# Builds build\jupiter.xex with the installed XDK. Usage: .\build.ps1 [-Debug] [-Out dir] [-Define X=1,Y]
param([switch]$Debug, [switch]$Public, [string]$Out, [string[]]$Define = @())
$ErrorActionPreference = 'Stop'
$x = $env:XEDK; if (-not $x) { throw 'XEDK is not set: install the Xbox 360 SDK first.' }
$bin = Join-Path $x 'bin\win32'; $here = $PSScriptRoot; $out = if ($Out) { $Out } else { Join-Path $here 'build' }
New-Item -ItemType Directory -Force $out | Out-Null
$env:PATH = "$bin;$env:PATH"; $env:INCLUDE = Join-Path $x 'include\xbox'; $env:LIB = Join-Path $x 'lib\xbox'
function Run($exe, $argv) { & (Join-Path $bin $exe) @argv | Where-Object { $_ -notmatch 'compilation succeeded' } | Out-Host; if ($LASTEXITCODE) { throw "$exe failed ($LASTEXITCODE)" } }
# The first line of every shader lists what to build: "// build: vs ps ps_lit:EMISSIVE=1,X=2". Entry point vs or ps, optional _suffix, optional defines.
# surface.hlsl with ps_lit gives surface_lit_ps.h holding g_surface_lit_ps.
foreach ($f in Get-ChildItem (Join-Path $here 'shaders') -Filter *.hlsl) {
  $line = Get-Content $f.FullName -TotalCount 1; if ($line -notmatch '^// build: (.+)$') { throw "$($f.Name): first line must be '// build: ...'" }
  foreach ($e in $Matches[1].Trim() -split '\s+') {
    $p = $e -split ':'; $stage = $p[0].Substring(0, 2); $n = "$($f.BaseName)$($p[0].Substring(2))_$stage"; $def = @(if ($p[1]) { $p[1] -split ',' | ForEach-Object { "/D$_" } })
    if ((Test-Path "$out\$n.h") -and (Get-Item "$out\$n.h").LastWriteTime -gt $f.LastWriteTime) { continue }
    Run 'fxc.exe' (@('/nologo','/T',"$($stage)_3_0",'/E',$stage,"/Fh$out\$n.h","/Vng_$n","/Fc$out\$n.txt") + $def + $f.FullName)
  }
}
$opt = if ($Debug) { @('/Od','/D_DEBUG','/MTd') } else { @('/Ox','/DNDEBUG','/MT') }
$lib = if ($Debug) { 'd3dx9d.lib','d3d9d.lib','xgraphicsd.lib','xapilibd.lib','xaudiod2.lib','xmcored.lib' } else { 'd3dx9.lib','d3d9.lib','xgraphics.lib','xapilib.lib','xaudio2.lib','xmcore.lib' }
# the visualizer of the user's own dashboard, only on the machine that has it and never in a release: tools\neon.mjs
$neon = Join-Path $here 'neon\neon.obj'; $hasNeon = -not $Public -and (Test-Path $neon); if ($hasNeon) { $Define += 'JUPITER_NEON' }
Run 'cl.exe' (@('/nologo','/c','/W3','/WX','/Zi','/GR-','/D_XBOX','/DXBOX','/fp:fast',"/I$out","/Fo$out\main.obj","/Fd$out\jupiter.pdb") + $opt + @(($Define -join ',') -split ',' | Where-Object { $_ } | ForEach-Object { "/D$_" }) + (Join-Path $here 'src\main.cpp'))
$lib += if ($Debug) { 'xavd.lib','xhttpd.lib','xauthd.lib','xonlined.lib' } else { 'xav.lib','xhttp.lib','xauth.lib','xonline.lib' }
# The film player's functions that choose decoders and open files get other names in a copy of their object, so that the player calls ours: see src\media_supply.h and media_reader.h
if (-not (Test-Path "$out\xmflookup.obj") -or (Get-Item "$out\xmflookup.obj").LastWriteTime -lt (Get-Item $PSCommandPath).LastWriteTime) {
  $xav = Join-Path $x 'lib\xbox\xav.lib'; $part = (& (Join-Path $bin 'link.exe') /lib /nologo /list $xav) -match '\\xmflookup\.obj$' | Select-Object -First 1; if (-not $part) { throw 'xav.lib is another version' }
  Run 'link.exe' @('/lib', '/nologo', "/extract:$part", "/out:$out\xmflookup.tmp", $xav); $latin = [Text.Encoding]::GetEncoding(28591); $t = $latin.GetString([IO.File]::ReadAllBytes("$out\xmflookup.tmp")); $n = $t.Replace('?XmfCreateDecoder@@YAJABU_GUID@@0', '?XmfCreateDecodeX@@YAJABU_GUID@@0').Replace('?XmfCreateMediaSource@@YAJPAUIMFByteStream', '?XmfCreateMediaSourcX@@YAJPAUIMFByteStream')
  if ($n -ceq $t) { throw 'xav.lib is another version' }; [IO.File]::WriteAllBytes("$out\xmflookup.obj", $latin.GetBytes($n)); Remove-Item "$out\xmflookup.tmp"
}
Run 'link.exe' (@('/nologo','/DEBUG','/OPT:REF','/OPT:ICF','/XEX:NO',"/OUT:$out\jupiter.exe","/PDB:$out\jupiter.pdb",'/PDBALTPATH:jupiter.pdb',"/MAP:$out\jupiter.map","$out\main.obj", "$out\xmflookup.obj") + @(if ($hasNeon) { $neon }) + $lib + 'xboxkrnl.lib')
# privilege 0: an open disc tray does not throw the program out, as for the console's own dashboard
Run 'imagexex.exe' @('/nologo','/TITLEID:0xFFFE07D1','/WORKSPACE:0x100000','/PRIVILEGE:0',"/OUT:$out\jupiter.xex","$out\jupiter.exe")
Copy-Item -Recurse -Force (Join-Path $here "media") $out
Get-Item "$out\jupiter.xex" | Select-Object Name, Length
