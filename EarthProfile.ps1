# Read the last completed UE CSV for each cap. No dependency on the local UE cache path.
param([ValidateSet(60,120)][int[]] $Cap = @(60,120))
$ErrorActionPreference = 'Stop'
foreach ($fps in $Cap) {
    $log = Join-Path $PSScriptRoot "Saved/Logs/Earth$fps.log"
    $target = Select-String -LiteralPath $log -Pattern 'Artwork target 3840x2160, pass 3, grains (\d+)'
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
    $rows = $lines[121..719] | ConvertFrom-Csv -Header $header
    if ($rows.Count -ne 599 -or !$rows[0].GPUTime) { throw "Unexpected CSV layout in $path" }
    $frames = @($rows | ForEach-Object { [double]$_.FrameTime } | Sort-Object)
    $gpu = @($rows | ForEach-Object { [double]$_.GPUTime } | Sort-Object)
    $mean = ($frames | Measure-Object -Average).Average
    [pscustomobject]@{
        Cap = $fps
        Grains = $target.Matches[-1].Groups[1].Value
        AverageFPS = [math]::Round(1000 / $mean, 2)
        FrameMs = [math]::Round($mean, 3)
        FrameP95Ms = $frames[569]
        GpuMs = [math]::Round(($gpu | Measure-Object -Average).Average, 3)
        GpuP95Ms = $gpu[569]
        Csv = Split-Path $path -Leaf
    }
}
