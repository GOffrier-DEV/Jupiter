# Runs test builds in Xenia and saves a screenshot of every world plus a planet-jump tour. Must pass before anything goes to the console.
# Usage: .\tests\xenia.ps1 -Xenia C:\path\xenia_canary.exe [-Only 0,1,2,3,4,tour] [-Adapter -2]     (-2 = software rendering, for machines without a GPU)
param([Parameter(Mandatory)][string]$Xenia, [string[]]$Only = @('0','1','2','3','4','tour'), [int]$Adapter = -1, [int]$Seconds = 14, [int]$TourSeconds = 45, [string[]]$Define = @())   # -Define adds compile flags to every test build
$ErrorActionPreference = 'Stop'; $root = Split-Path $PSScriptRoot; $shots = Join-Path $root 'build\xenia'; New-Item -ItemType Directory -Force $shots | Out-Null
Add-Type -AssemblyName System.Drawing
Add-Type 'using System;using System.Runtime.InteropServices;public class Win{[DllImport("user32.dll")]public static extern bool PrintWindow(IntPtr h,IntPtr d,uint f);[DllImport("user32.dll")]public static extern bool ShowWindow(IntPtr h,int n);[DllImport("user32.dll")]public static extern bool GetWindowRect(IntPtr h,out R r);public struct R{public int l,t,r,b;}}'
$bad = 0; $gate = New-Object Threading.Semaphore 3, 3, 'JupiterXenia'     # at most three emulators at once on this machine
foreach ($n in $Only) {
  $dir = Join-Path $root "build\test"; $def = if ($n -eq 'tour') { 'TEST_TOUR' } else { "TEST_TAB=$n" }
  & (Join-Path $root 'build.ps1') -Out $dir -Define (@($def) + $Define) | Out-Null
  $log = "$shots\$n.log"; Remove-Item $log, "$shots\$n.png" -ErrorAction SilentlyContinue
  # tiled shared memory loses index buffers on the software renderer: every indexed draw silently disappears
  # Xenia marks live textures as unreadable after a neighbouring block is freed, which turns the whole picture black
  $a = @("`"$dir\jupiter.xex`"", '--gpu=d3d12', "--d3d12_adapter=$Adapter", '--d3d12_tiled_shared_memory=false', "`"--log_file=$log`"", '--log_level=3', '--flush_log=true', '--apu=nop', '--hid=nop', '--discord=false', '--headless=true', '--gpu_allow_invalid_upload_range=true')
  [void]$gate.WaitOne()
  try {
  $p = Start-Process $Xenia -ArgumentList $a -WorkingDirectory (Split-Path $Xenia) -PassThru
  $t = [Diagnostics.Stopwatch]::StartNew(); $end = if ($n -eq 'tour') { $TourSeconds } else { $Seconds }
  while ($t.Elapsed.TotalSeconds -lt $end -and -not $p.HasExited) { Start-Sleep -Milliseconds 250 }
  if ($p.HasExited) { "FAIL $n : Xenia exited by itself"; $bad++; continue }
  $p.Refresh(); [void][Win]::ShowWindow($p.MainWindowHandle, 4); Start-Sleep -Milliseconds 700; $r = New-Object Win+R; [void][Win]::GetWindowRect($p.MainWindowHandle, [ref]$r); $w = $r.r - $r.l; $h = $r.b - $r.t; $lit = 0
  if ($w -gt 400) {
    $b = New-Object Drawing.Bitmap $w, $h; $g = [Drawing.Graphics]::FromImage($b); $dc = $g.GetHdc(); [void][Win]::PrintWindow($p.MainWindowHandle, $dc, 2); $g.ReleaseHdc($dc); $b.Save("$shots\$n.png")
    for ($y = 60; $y -lt $h - 100; $y += 12) { for ($x = 20; $x -lt $w - 20; $x += 12) { if ($b.GetPixel($x, $y).GetBrightness() -gt .1) { $lit++ } } }
  }
  Stop-Process -Id $p.Id -Force; $p.WaitForExit()
  } finally { [void]$gate.Release() }
  $frames = [regex]::Matches((Get-Content $log -Raw), 'VdRetrainEDRAM\(').Count                       # called once per presented frame
  $fatal = Select-String -Path $log -Pattern 'JUPITER FATAL|Unhandled exception|CRASH' -Quiet
  $ok = -not $fatal -and $frames -gt 5 -and $lit -gt 100; if (-not $ok) { $bad++ }
  "$(if ($ok) {'ok  '} else {'FAIL'}) $n : $lit lit samples, $frames frames$(if ($fatal) {', fatal error in log'})"
}
if ($bad) { "$bad failed"; exit 1 } else { "all passed, screenshots in $shots" }
