# Read the last completed UE CSV for each cap. No dependency on the local UE cache path.
param([ValidateSet(60,120)][int[]] $Cap = @(60,120),
      [ValidateSet('Earth','Geology')][string] $Series = 'Earth',
      [switch] $Stress)
if ($Stress) { $Series = 'Geology'; $Cap = @(60) }
$pass = if ($Series -eq 'Geology') { 7 } else { 3 }
$ErrorActionPreference = 'Stop'
foreach ($fps in $Cap) {
    $suffix = if ($Stress) { 'Stress' } else { "$fps" }
    $log = Join-Path $PSScriptRoot "Saved/Logs/$Series$suffix.log"
    $target = Select-String -LiteralPath $log -Pattern "Artwork target 3840x2160, pass $pass, grains (\d+)"
    if ($Stress) {
        # ExitAfterCsvProfiling bypasses the HUD's 800-frame profile exit and its target log.
        foreach ($setting in 'systemresolution.resx="3840"', 'systemresolution.resy="2160"', 'om.Geology = "4"', 'om.Speed = "1"', 'om.BiomePeriod = "10"') {
            if (!(Select-String -SimpleMatch -LiteralPath $log -Pattern $setting -Quiet)) { throw "Missing $setting" }
        }
        $target = Select-String -LiteralPath $log -Pattern 'om.PigmentCount = "(\d+)"'
    }
    $written = Select-String -LiteralPath $log -Pattern 'Writing CSV to file\s*:\s*(.+\.csv)'
    if (!$target -or !$written) { throw "Missing completed 4K profile in $log" }
    $path = $written.Matches[-1].Groups[1].Value
    $lines = Get-Content -LiteralPath $path
    # Drop the first 120 startup frames and the last frame with incomplete GPU timings.
    # UE can repeat unrelated stat names, which PowerShell rejects as duplicate properties.
    $columns = $lines[0].Split(',')
    $header = for ($i = 0; $i -lt $columns.Count; $i++) {
        if ($columns[$i] -in 'FrameTime','GPUTime') { $columns[$i] } else { "Stat$i" }
    }
    $end = if ($Stress) { 4199 } else { 719 }
    $rows = $lines[121..$end] | ConvertFrom-Csv -Header $header
    if ($rows.Count -ne ($end - 120) -or !$rows[0].GPUTime) { throw "Unexpected CSV layout in $path" }
    $frames = @($rows | ForEach-Object { [double]$_.FrameTime } | Sort-Object)
    $gpu = @($rows | ForEach-Object { [double]$_.GPUTime } | Sort-Object)
    $p95 = [int][math]::Ceiling(0.95 * $frames.Count) - 1
    $mean = ($frames | Measure-Object -Average).Average
    [pscustomobject]@{
        Series = $Series
        SampledFrames = $frames.Count
        Cap = $fps
        Grains = $target.Matches[-1].Groups[1].Value
        Dust = if ($pass -eq 7) { [math]::Floor([int]$target.Matches[-1].Groups[1].Value / 8) } else { 0 }
        AverageFPS = [math]::Round(1000 / $mean, 2)
        FrameMs = [math]::Round($mean, 3)
        FrameP95Ms = $frames[$p95]
        FrameP99Ms = $frames[[int][math]::Ceiling(0.99 * $frames.Count) - 1]
        WorstFrameMs = $frames[-1]
        FramesOver20Ms = @($frames | Where-Object { $_ -gt 20 }).Count
        GpuMs = [math]::Round(($gpu | Measure-Object -Average).Average, 3)
        GpuP95Ms = $gpu[$p95]
        Csv = Split-Path $path -Leaf
    }
}
