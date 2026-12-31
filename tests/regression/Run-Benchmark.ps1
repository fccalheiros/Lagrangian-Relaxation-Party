<#
.SYNOPSIS
    Performance benchmark: runs every case of a cases file several times and
    reports robust timing statistics, optionally comparing two executables.

.DESCRIPTION
    The time of a run is the one the solver writes in the "be" trace record
    (seconds and CPU seconds), so process start-up is not counted.

    Runs are interleaved: each repetition goes through every case, and with a
    baseline the two executables alternate which one runs first. Noise that
    lasts a few minutes is then spread over cases and versions.

    Slow outliers are removed per case with the modified z-score
    0.6745 * (x - median) / MAD, dropping z > 3.5 (Iglewicz and Hoaglin).
    Only slow runs are dropped, since noise makes a run slower, never faster.
    The MAD has a floor of 1% of the median, so that runs a few milliseconds
    apart are not taken as outliers. The statistic reported is the mean of
    the remaining runs.

    With a baseline, each case gets the ratio candidate / baseline of those
    means and a two-sided Mann-Whitney p-value computed on all runs; the
    overall figure is the geometric mean of the ratios.

    Traces go to a temporary folder deleted at the end. Only the analysis
    (a .csv and a .txt report) and the time of each run (_runs.csv) are
    saved, in the results folder.

.PARAMETER Exe
    Executable to measure (candidate).

.PARAMETER BaselineExe
    Optional executable to compare against.

.PARAMETER Runs
    Repetitions of each case. Default 10.

.PARAMETER CasesFile
    JSON file with the cases. A relative path is resolved against the script
    folder. Default: cases.json.

.PARAMETER ResultsDir
    Folder for the analysis files. Default: benchmarks, beside the script.

.PARAMETER Label
    Base name of the analysis files. Default: date, time and versions.

.EXAMPLE
    .\Run-Benchmark.ps1 -Exe new\Mestrado.exe -BaselineExe old\Mestrado.exe
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Exe,

    [string]$BaselineExe,

    [ValidateRange(1, 1000)]
    [int]$Runs = 10,

    [string]$CasesFile = 'cases.json',

    [string]$ResultsDir,

    [string]$Label
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root         = $PSScriptRoot
$repoRoot     = (Resolve-Path (Join-Path $root '..\..')).Path
$instancesDir = Join-Path $repoRoot 'Instances'
$configsDir   = Join-Path $root 'configs'
if (-not $ResultsDir) { $ResultsDir = Join-Path $root 'benchmarks' }

$invariant = [System.Globalization.CultureInfo]::InvariantCulture
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)

# ------------------------------------------------------------
# Statistics
# ------------------------------------------------------------

function Get-Median([double[]]$values) {
    $sorted = $values | Sort-Object
    $count = $sorted.Count
    if ($count % 2 -eq 1) { return [double]$sorted[($count - 1) / 2] }
    return ([double]$sorted[$count / 2 - 1] + [double]$sorted[$count / 2]) / 2
}

# Mean, median, minimum and coefficient of variation after removing slow outliers by modified z-score.
function Get-RobustStats([double[]]$values) {
    $median = Get-Median $values
    $deviations = foreach ($v in $values) { [math]::Abs($v - $median) }
    $mad = [math]::Max((Get-Median $deviations), 0.01 * $median)

    $kept = @()
    foreach ($v in $values) {
        if ($mad -eq 0 -or 0.6745 * ($v - $median) / $mad -le 3.5) { $kept += $v }
    }

    $mean = ($kept | Measure-Object -Average).Average
    $variance = 0.0
    foreach ($v in $kept) { $variance += ($v - $mean) * ($v - $mean) }
    $cv = 0.0
    if ($kept.Count -gt 1 -and $mean -gt 0) { $cv = [math]::Sqrt($variance / ($kept.Count - 1)) / $mean }

    return [pscustomobject]@{
        Mean    = $mean
        Median  = $median
        Min     = ($values | Measure-Object -Minimum).Minimum
        CV      = $cv
        Removed = $values.Count - $kept.Count
    }
}

# Standard normal cumulative distribution (Abramowitz and Stegun 7.1.26).
function Get-NormalCdf([double]$z) {
    $x = [math]::Abs($z) / [math]::Sqrt(2)
    $t = 1 / (1 + 0.3275911 * $x)
    $poly = $t * (0.254829592 + $t * (-0.284496736 + $t * (1.421413741 + $t * (-1.453152027 + $t * 1.061405429))))
    $erf = 1 - $poly * [math]::Exp(-$x * $x)
    if ($z -ge 0) { return (1 + $erf) / 2 }
    return (1 - $erf) / 2
}

# Two-sided Mann-Whitney p-value, normal approximation with tie and continuity corrections.
function Get-MannWhitneyP([double[]]$first, [double[]]$second) {
    $n1 = $first.Count
    $n2 = $second.Count
    $total = $n1 + $n2

    $pooled = @()
    foreach ($v in $first)  { $pooled += [pscustomobject]@{ Value = $v; First = $true } }
    foreach ($v in $second) { $pooled += [pscustomobject]@{ Value = $v; First = $false } }
    $pooled = @($pooled | Sort-Object Value)

    $rankSumFirst = 0.0
    $tieTerm = 0.0
    $i = 0
    while ($i -lt $total) {
        $j = $i
        while ($j + 1 -lt $total -and $pooled[$j + 1].Value -eq $pooled[$i].Value) { $j++ }
        $averageRank = ($i + $j) / 2 + 1
        for ($k = $i; $k -le $j; $k++) {
            if ($pooled[$k].First) { $rankSumFirst += $averageRank }
        }
        $tied = $j - $i + 1
        $tieTerm += $tied * $tied * $tied - $tied
        $i = $j + 1
    }

    $u = $rankSumFirst - $n1 * ($n1 + 1) / 2
    $meanU = $n1 * $n2 / 2
    $varianceU = $n1 * $n2 / 12 * (($total + 1) - $tieTerm / ($total * ($total - 1)))
    if ($varianceU -le 0) { return 1.0 }

    $z = ([math]::Abs($u - $meanU) - 0.5) / [math]::Sqrt($varianceU)
    if ($z -lt 0) { $z = 0 }
    return 2 * (1 - (Get-NormalCdf $z))
}

# ------------------------------------------------------------
# Runs
# ------------------------------------------------------------

# Runs one case and returns the times, value and nodes of its "be" record.
function Invoke-Run($case, [string]$executable, [string]$workDir) {
    $trace = Join-Path $workDir 'trace.jsonl'
    if (Test-Path $trace) { Remove-Item $trace -Force }

    $instancePath = Join-Path $instancesDir $case.instance
    $configPath   = Join-Path $configsDir $case.config
    $process = Start-Process -FilePath $executable `
        -ArgumentList @("`"$instancePath`"", "`"$configPath`"", '--trace', 'trace.jsonl') `
        -WorkingDirectory $workDir `
        -RedirectStandardOutput (Join-Path $workDir 'stdout.log') `
        -RedirectStandardError (Join-Path $workDir 'stderr.log') `
        -NoNewWindow -Wait -PassThru
    if ($process.ExitCode -ne 0) { throw "$($case.name): exit code $($process.ExitCode)" }

    $record = $null
    foreach ($line in [System.IO.File]::ReadLines($trace)) {
        if ($line.StartsWith('["be"')) { $record = $line }
    }
    if (-not $record) { throw "$($case.name): no be record in the trace" }

    $fields = $record | ConvertFrom-Json
    return [pscustomobject]@{
        Nodes      = [int]$fields[1]
        Value      = [string]$fields[3]
        Seconds    = [double]$fields[5]
        CpuSeconds = [double]$fields[6]
    }
}

function Get-ExeVersion([string]$executable) {
    return ((& $executable --version) | Select-Object -First 1).Trim()
}

function Format-Number([double]$value, [string]$format) {
    return $value.ToString($format, $invariant)
}

# ------------------------------------------------------------
# Main
# ------------------------------------------------------------

$casesPath = $CasesFile
if (-not [System.IO.Path]::IsPathRooted($casesPath)) { $casesPath = Join-Path $root $casesPath }
$cases = @((Get-Content -Raw -Encoding UTF8 -Path $casesPath | ConvertFrom-Json).cases)

$versions = @()
if ($BaselineExe) {
    $path = (Resolve-Path $BaselineExe).Path
    $versions += [pscustomobject]@{ Role = 'baseline'; Path = $path; Version = (Get-ExeVersion $path) }
}
$path = (Resolve-Path $Exe).Path
$versions += [pscustomobject]@{ Role = 'candidate'; Path = $path; Version = (Get-ExeVersion $path) }

$started = Get-Date
if (-not $Label) {
    $Label = $started.ToString('yyyyMMdd-HHmm') + '_' + (($versions | ForEach-Object { $_.Version }) -join '-vs-')
}

$workDir = Join-Path ([System.IO.Path]::GetTempPath()) ('benchmark-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $workDir | Out-Null

$measures = @{}
foreach ($case in $cases) {
    foreach ($v in $versions) { $measures["$($case.name)|$($v.Role)"] = New-Object System.Collections.ArrayList }
}

try {
    for ($run = 1; $run -le $Runs; $run++) {
        Write-Host ("Run {0}/{1} ..." -f $run, $Runs)
        $order = $versions
        if ($versions.Count -eq 2 -and $run % 2 -eq 0) { $order = @($versions[1], $versions[0]) }
        foreach ($case in $cases) {
            foreach ($v in $order) {
                $result = Invoke-Run $case $v.Path $workDir
                [void]$measures["$($case.name)|$($v.Role)"].Add($result)
            }
        }
    }
}
finally {
    Remove-Item $workDir -Recurse -Force -ErrorAction SilentlyContinue
}

# ------------------------------------------------------------
# Analysis
# ------------------------------------------------------------

$rows = @()
$logRatioSum = 0.0
foreach ($case in $cases) {
    $row = [ordered]@{ Case = $case.name }
    $outcomes = @()
    $seconds = @{}
    foreach ($v in $versions) {
        $list = $measures["$($case.name)|$($v.Role)"]
        $seconds[$v.Role] = [double[]]@($list | ForEach-Object { $_.Seconds })
        $stats = Get-RobustStats $seconds[$v.Role]
        $cpuStats = Get-RobustStats ([double[]]@($list | ForEach-Object { $_.CpuSeconds }))
        $prefix = $v.Role.Substring(0, 1).ToUpper() + $v.Role.Substring(1)
        $row["${prefix}Mean"]    = $stats.Mean
        $row["${prefix}Median"]  = $stats.Median
        $row["${prefix}Min"]     = $stats.Min
        $row["${prefix}CV"]      = $stats.CV
        $row["${prefix}Removed"] = $stats.Removed
        $row["${prefix}CpuMean"] = $cpuStats.Mean
        $outcomes += @($list | ForEach-Object { "$($_.Value)/$($_.Nodes)" })
    }
    $row['SameResult'] = (@($outcomes | Select-Object -Unique).Count -eq 1)
    if ($BaselineExe) {
        $row['Ratio'] = $row['CandidateMean'] / $row['BaselineMean']
        $row['PValue'] = Get-MannWhitneyP $seconds['baseline'] $seconds['candidate']
        $logRatioSum += [math]::Log($row['Ratio'])
    }
    $rows += [pscustomobject]$row
}

New-Item -ItemType Directory -Path $ResultsDir -Force | Out-Null
$csvPath  = Join-Path $ResultsDir "$Label.csv"
$txtPath  = Join-Path $ResultsDir "$Label.txt"
$runsPath = Join-Path $ResultsDir "${Label}_runs.csv"

$runLines = @('Case,Role,Version,Run,Seconds,CpuSeconds,Value,Nodes')
foreach ($case in $cases) {
    foreach ($v in $versions) {
        $list = $measures["$($case.name)|$($v.Role)"]
        for ($i = 0; $i -lt $list.Count; $i++) {
            $m = $list[$i]
            $runLines += ('{0},{1},{2},{3},{4},{5},{6},{7}' -f $case.name, $v.Role, $v.Version, ($i + 1),
                (Format-Number $m.Seconds 'G9'), (Format-Number $m.CpuSeconds 'G9'), $m.Value, $m.Nodes)
        }
    }
}
[System.IO.File]::WriteAllLines($runsPath, [string[]]$runLines, $utf8NoBom)

$csvLines = @()
$columns = $rows[0].PSObject.Properties.Name
$csvLines += ($columns -join ',')
foreach ($r in $rows) {
    $cells = foreach ($c in $columns) {
        $value = $r.$c
        if ($value -is [double]) { Format-Number $value 'G6' } else { [string]$value }
    }
    $csvLines += ($cells -join ',')
}
[System.IO.File]::WriteAllLines($csvPath, [string[]]$csvLines, $utf8NoBom)

$report = @()
$report += "Benchmark   $($started.ToString('yyyy-MM-dd HH:mm'))"
$report += "Cases       $(Split-Path $casesPath -Leaf) ($($cases.Count)), $Runs runs each, interleaved"
foreach ($v in $versions) { $report += ("{0,-11} {1}  {2}" -f ($v.Role.Substring(0, 1).ToUpper() + $v.Role.Substring(1)), $v.Version, $v.Path) }
$report += 'Time        solver seconds from the "be" record'
$report += 'Outliers    slow runs with modified z-score above 3.5 removed (MAD floor 1% of median); mean of the rest'
if ($BaselineExe) { $report += 'Comparison  ratio candidate/baseline; p: two-sided Mann-Whitney on all runs' }
$report += ''

$header = "{0,-46} {1,9} {2,9} {3,6} {4,4}" -f 'Case', 'Mean(s)', 'Median', 'CV%', 'Out'
if ($BaselineExe) {
    $header = "{0,-46} {1,9} {2,6} {3,4} {4,9} {5,6} {6,4} {7,8} {8,7}" -f 'Case', 'Base(s)', 'CV%', 'Out', 'New(s)', 'CV%', 'Out', 'Ratio', 'p'
}
$report += $header
foreach ($r in $rows) {
    $mark = ''
    if (-not $r.SameResult) { $mark = '  RESULT DIFFERS' }
    if ($BaselineExe) {
        $report += ("{0,-46} {1,9} {2,6} {3,4} {4,9} {5,6} {6,4} {7,8} {8,7}{9}" -f $r.Case,
            (Format-Number $r.BaselineMean 'F3'), (Format-Number ($r.BaselineCV * 100) 'F1'), $r.BaselineRemoved,
            (Format-Number $r.CandidateMean 'F3'), (Format-Number ($r.CandidateCV * 100) 'F1'), $r.CandidateRemoved,
            (Format-Number $r.Ratio 'F3'), (Format-Number $r.PValue 'F3'), $mark)
    }
    else {
        $report += ("{0,-46} {1,9} {2,9} {3,6} {4,4}{5}" -f $r.Case,
            (Format-Number $r.CandidateMean 'F3'), (Format-Number $r.CandidateMedian 'F3'),
            (Format-Number ($r.CandidateCV * 100) 'F1'), $r.CandidateRemoved, $mark)
    }
}

if ($BaselineExe) {
    $geometricMean = [math]::Exp($logRatioSum / $rows.Count)
    $significant = @($rows | Where-Object { $_.PValue -lt 0.05 })
    $report += ''
    $report += ("Geometric mean of ratios: {0} ({1}%)" -f (Format-Number $geometricMean 'F4'), (Format-Number (($geometricMean - 1) * 100) '+0.0;-0.0'))
    $report += ("Cases with p < 0.05: {0} of {1}" -f $significant.Count, $rows.Count)
}

[System.IO.File]::WriteAllLines($txtPath, [string[]]$report, $utf8NoBom)
$report | ForEach-Object { Write-Host $_ }
Write-Host ''
Write-Host "Saved: $csvPath"
Write-Host "Saved: $txtPath"
Write-Host "Saved: $runsPath"
