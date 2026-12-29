# Jupiter in different video modes in Xenia; each run saves its finished picture to build\modes\<mode>\shot0.bin. Three at a time, about a minute and a half.
# First: .\build.ps1 -Out build\test -Define TEST_TAB=4,TEST_STEP=2,TEST_WAIT=24,TEST_PAD=S   then: .\tests\modes.ps1 -Xenia <xenia_canary.exe> -Root <this folder>. w = wide
param([string]$Xenia, [string]$Root)
$dir = "$Root\build\modes"; New-Item -ItemType Directory -Force $dir | Out-Null
$modes = '1920x1080w','640x480','640x480w','1280x1024w','1024x768','1680x1050w'
$run = @(); $queue = New-Object Collections.Queue; $modes | % { $queue.Enqueue($_) }; $sw = [Diagnostics.Stopwatch]::StartNew()
while (($queue.Count -or $run.Count) -and $sw.Elapsed.TotalSeconds -lt 118) {
  while ($run.Count -lt 3 -and $queue.Count) {
    $m = $queue.Dequeue(); $d = "$dir\$m"; New-Item -ItemType Directory -Force $d | Out-Null; Copy-Item "$Root\build\test\jupiter.xex" $d -Force; Get-ChildItem $d -Filter 'shot*' | Remove-Item
    if (-not (Test-Path "$d\media")) { New-Item -ItemType Junction -Path "$d\media" -Target "$Root\media" | Out-Null }
    $null = $m -match '^(\d+)x(\d+)(w?)$'; $w = $Matches[1]; $h = $Matches[2]; $wide = if ($Matches[3]) { 'true' } else { 'false' }
    $a = @("`"$d\jupiter.xex`"", '--gpu=d3d12', '--d3d12_adapter=-1', '--d3d12_tiled_shared_memory=false', "`"--log_file=$d\x.log`"", '--log_level=3', '--flush_log=true', '--apu=nop', '--hid=nop', '--discord=false', '--headless=true', '--readback_resolve=full', '--allow_game_relative_writes=true', '--gpu_allow_invalid_upload_range=true', '--internal_display_resolution=17', "--internal_display_resolution_x=$w", "--internal_display_resolution_y=$h", "--widescreen=$wide")
    $run += [pscustomobject]@{ m = $m; d = $d; p = (Start-Process $Xenia -ArgumentList $a -WorkingDirectory (Split-Path $Xenia) -PassThru -WindowStyle Minimized); t = $sw.Elapsed.TotalSeconds }
  }
  Start-Sleep -Milliseconds 400
  foreach ($r in @($run)) { $s = Get-Item "$($r.d)\shot0.bin" -ErrorAction SilentlyContinue; $old = $sw.Elapsed.TotalSeconds - $r.t; $done = $s -and $s.Length -gt 0 -and ((Get-Date) - $s.LastWriteTime).TotalSeconds -gt 1.2
    if ($done -or $old -gt 55 -or $r.p.HasExited) { $by = $r.p.HasExited; if (-not $by) { Stop-Process -Id $r.p.Id -Force }; "{0,-11} {1} bytes, {2:n0} s{3}{4}" -f $r.m, $(if ($s) { $s.Length } else { 0 }), $old, $(if ($by) { ', EXITED BY ITSELF' }), $(if (Select-String -Path "$($r.d)\x.log" -Pattern 'JUPITER FATAL|CRASH' -Quiet) { ', FATAL' }); $run = @($run | ? { $_.m -ne $r.m }) } }
}
foreach ($r in $run) { Stop-Process -Id $r.p.Id -Force; "$($r.m) not finished" }
