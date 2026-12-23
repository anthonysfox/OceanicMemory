# Read the last completed UE CSV for each cap. No dependency on the local UE cache path.
param([ValidateSet(60,120)][int[]] $Cap = @(60,120),
      [ValidateSet('Earth','Geology','GeologyNative','Focus','Evolve','Remember')][string] $Series = 'Earth',
      [switch] $Stress,
      [switch] $InspectHitches)
if ($Stress) {
    if ($Series -eq 'Earth') { $Series = 'Geology' }
    $Cap = @(60)
}
$pass = switch ($Series) {
    'Earth'         { 3 }
    'Geology'       { 7 }
    'GeologyNative' { 7 }
    'Focus'         { 11 }
    'Evolve'        { 22 }
    'Remember'      { 24 }
}
$requireFullscreen = $Series -in @('GeologyNative','Focus','Evolve','Remember')
$ErrorActionPreference = 'Stop'
foreach ($fps in $Cap) {
    $suffix = if ($Stress) { 'Stress' } else { "$fps" }
    $log = Join-Path $PSScriptRoot "Saved/Logs/$Series$suffix.log"
    if ($requireFullscreen) {
        if (Select-String -SimpleMatch -LiteralPath $log -Pattern '4K resolution fallback detected' -Quiet) {
            throw "4K fallback warning detected in $log"
        }
        $surf = Select-String -LiteralPath $log -Pattern 'Display surfaces \[.+\]: canvas=3840x2160, artworkRT=3840x2160, viewport=3840x2160'
        $bb = Select-String -LiteralPath $log -Pattern 'Display backbuffer \[.+\]: backbuffer=3840x2160'
        if (!$surf -or !$bb) { throw "Missing verified 3840x2160 canvas/RT/viewport/backbuffer logs in $log" }
    }
    $target = Select-String -LiteralPath $log -Pattern "Artwork target 3840x2160, pass $pass, grains (\d+)"
    if ($Stress -and !$target) {
        $passCmd = if ($Series -eq 'Focus') { 'om.Focus = "4"' } else { 'om.Geology = "4"' }
        foreach ($setting in 'systemresolution.resx="3840"', 'systemresolution.resy="2160"', $passCmd, 'om.Speed = "1"', 'om.BiomePeriod = "10"') {
            if (!(Select-String -SimpleMatch -LiteralPath $log -Pattern $setting -Quiet)) { throw "Missing $setting in $log" }
        }
        $target = Select-String -LiteralPath $log -Pattern 'om.PigmentCount = "(\d+)"'
    }
    $written = Select-String -LiteralPath $log -Pattern 'Writing CSV to file\s*:\s*(.+\.csv)'
    if (!$target -or !$written) { throw "Missing completed 4K profile in $log" }
    $path = $written.Matches[-1].Groups[1].Value
    $lines = Get-Content -LiteralPath $path
    # Drop the first 120 startup frames and the last frame with incomplete GPU timings.
    $columns = $lines[0].Split(',')
    $keep = @('FrameTime','GPUTime','GameThreadTime','RenderThreadTime','RHIThreadTime','OMPigmentFlow','OMPigmentPressure','OMPigmentAdvect','OMPigmentDeposit','OMPigmentFilter','OMPigmentRaster','OMPigmentShade','OMPigmentResolve')
    $seen = @{}
    $header = for ($i = 0; $i -lt $columns.Count; $i++) {
        $c = $columns[$i]
        if (($c -in $keep) -and !$seen.ContainsKey($c)) { $seen[$c] = $true; $c } else { "Stat$i" }
    }
    $end = if ($Stress) { 4199 } else { 719 }
    $rows = $lines[121..$end] | ConvertFrom-Csv -Header $header
    if ($rows.Count -ne ($end - 120) -or !$rows[0].GPUTime) { throw "Unexpected CSV layout in $path" }
    $frames = @($rows | ForEach-Object { [double]$_.FrameTime } | Sort-Object)
    $gpu = @($rows | ForEach-Object { [double]$_.GPUTime } | Sort-Object)
    $p95 = [int][math]::Ceiling(0.95 * $frames.Count) - 1
    $p99 = [int][math]::Ceiling(0.99 * $frames.Count) - 1
    $mean = ($frames | Measure-Object -Average).Average
    $grains = [int]$target.Matches[-1].Groups[1].Value
    [pscustomobject]@{
        Series = $Series
        Mode = if ($requireFullscreen) { 'Fullscreen4K' } else { 'Windowed4K' }
        SampledFrames = $frames.Count
        Cap = $fps
        Grains = $grains
        Dust = if ($pass -ge 7) { [math]::Floor($grains / 8) } else { 0 }
        AverageFPS = [math]::Round(1000 / $mean, 2)
        FrameMs = [math]::Round($mean, 3)
        FrameP95Ms = [math]::Round($frames[$p95], 3)
        FrameP99Ms = [math]::Round($frames[$p99], 3)
        WorstFrameMs = [math]::Round($frames[-1], 3)
        FramesOver20Ms = @($frames | Where-Object { $_ -gt 20 }).Count
        GpuMs = [math]::Round(($gpu | Measure-Object -Average).Average, 3)
        GpuP95Ms = [math]::Round($gpu[$p95], 3)
        Csv = Split-Path $path -Leaf
    }
    if ($InspectHitches) {
        $idx = 121
        foreach ($r in $rows) {
            if ([double]$r.FrameTime -gt 20.0) {
                Write-Host ("  Hitch [{0} {1}fps] frame={2}: Frame={3}ms GPU={4}ms GT={5}ms RT={6}ms RHI={7}ms" -f $Series, $fps, $idx, $r.FrameTime, $r.GPUTime, $r.GameThreadTime, $r.RenderThreadTime, $r.RHIThreadTime)
            }
            $idx++
        }
    }
}
