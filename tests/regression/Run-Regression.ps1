<#
.SYNOPSIS
    Regression test: runs every case listed in a cases file (default
    cases.json) and compares the normalized outputs against a baseline.

.DESCRIPTION
    Each case runs in its own folder under output\<case>. The tree and
    solution (.json) and the console output are compared with the baseline:
    node run times are ignored and the console output is normalized (timings,
    thread ids, wall-clock times and the profiling report are removed). A summary (instance, configuration, status, value, nodes,
    iterations) is also extracted and compared.

    Baseline sources:
      - default: the stored references in references\<case>;
      - -BaselineCommit: the given commit is extracted, built (Release x64)
        and run in a temporary folder, which is deleted at the end. Cases,
        configs and instances always come from the current working tree.

    With -UpdateReferences the normalized outputs replace the stored
    references of the selected cases; references of other cases are kept.

    Exit code: 0 when every case matches, 1 otherwise.

.PARAMETER Exe
    Path to the Mestrado executable to test (use a Release build).

.PARAMETER UpdateReferences
    Regenerate the stored references instead of comparing.

.PARAMETER BaselineCommit
    Commit (hash, branch or tag) used as baseline instead of the stored references.

.PARAMETER WindowsSdkVersion
    Windows SDK used to build the baseline commit. Default: latest installed.

.PARAMETER CasesFile
    JSON file with the cases to run. A relative path is resolved against the
    script folder. Default: cases.json.

.PARAMETER Case
    Optional list of case names (as in the cases file) to run.

.PARAMETER First
    Runs only the first N selected cases, in cases file order (quick check).
    Default 0: all cases.

.EXAMPLE
    .\Run-Regression.ps1 -Exe ..\..\VSFiles\x64\Release\Mestrado.exe -First 3

.EXAMPLE
    .\Run-Regression.ps1 -Exe ..\..\VSFiles\x64\Release\Mestrado.exe

.EXAMPLE
    .\Run-Regression.ps1 -Exe ..\..\VSFiles\x64\Release\Mestrado.exe -BaselineCommit c04aee7

.EXAMPLE
    .\Run-Regression.ps1 -Exe ..\..\VSFiles\x64\Release\Mestrado.exe -UpdateReferences

.EXAMPLE
    .\Run-Regression.ps1 -Exe ..\..\VSFiles\x64\Release\Mestrado.exe -CasesFile cases_100x100.json
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Exe,

    [switch]$UpdateReferences,

    [string]$BaselineCommit,

    [string]$WindowsSdkVersion,

    [string]$CasesFile = 'cases.json',

    [string[]]$Case,

    [ValidateRange(0, [int]::MaxValue)]
    [int]$First = 0
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if ($UpdateReferences -and $BaselineCommit) {
    throw '-UpdateReferences and -BaselineCommit cannot be used together.'
}

$root          = $PSScriptRoot
$repoRoot      = (Resolve-Path (Join-Path $root '..\..')).Path
$instancesDir  = Join-Path $repoRoot 'Instances'
$configsDir    = Join-Path $root 'configs'
$referencesDir = Join-Path $root 'references'
$outputDir     = Join-Path $root 'output'
$exePath       = (Resolve-Path $Exe).Path

$utf8NoBom = New-Object System.Text.UTF8Encoding($false)

$comparedFiles = @('tree.json', 'solution.json', 'trace.txt', 'summary.json')

# Returns the trace lines without run-dependent content, grouped by node.
# Run-level records (no node id) come first. Within a node the order of the file is kept,
# so parallel runs, which interleave nodes, compare equal to sequential ones.
function Get-NormalizedTrace([string]$path) {
    $runLevel = New-Object System.Collections.Generic.List[string]
    $byNode = New-Object 'System.Collections.Generic.SortedDictionary[int,System.Collections.Generic.List[string]]'
    foreach ($line in [System.IO.File]::ReadAllLines($path, $utf8NoBom)) {
        if ($line -match '^\["(vr|pf|tr)",') { continue }
        if ($line -match '^\["(n|e)",') { $line = $line -replace ',\d+,"[^"]*"\]$', ']' }
        elseif ($line -match '^\["(ns|be)",') { $line = $line -replace ',[^,]*,[^,]*\]$', ']' }
        elseif ($line -match '^\["mi",') { $line = $line -replace ',[^,]*((,[^,]*){3})\]$', '$1]' }

        if ($line -match '^\["(cf|wn|pb|pt|ec|be|bs)",') { $runLevel.Add($line) }
        elseif ($line -match '^\[(\d+),' -or $line -match '^\["[a-z0-9]+",(\d+)') {
            $node = [int]$Matches[1]
            if (-not $byNode.ContainsKey($node)) { $byNode[$node] = New-Object System.Collections.Generic.List[string] }
            $byNode[$node].Add($line)
        }
        else { $runLevel.Add($line) }
    }
    $result = New-Object System.Collections.Generic.List[string]
    $result.AddRange($runLevel)
    foreach ($lines in $byNode.Values) { $result.AddRange($lines) }
    return ,$result.ToArray()
}

function Get-InvariantDouble([string]$text) {
    return [double]::Parse($text, [System.Globalization.CultureInfo]::InvariantCulture)
}

# Short hash of the working tree commit, with '+' when tracked files have uncommitted changes.
function Get-WorkingTreeCommit {
    $sha = (& git -C $repoRoot rev-parse --short HEAD)
    if ($LASTEXITCODE -ne 0) { return $null }
    if (& git -C $repoRoot status --porcelain --untracked-files=no) { $sha += '+' }
    return $sha
}

# Extracts the results of a run from its trace.
# The instance and configuration names also label the run in the web viewer.
# The info block is not compared: it holds the viewer label and run-dependent data.
function Get-Summary($case, [string]$tracePath, [int]$exitCode, [string]$commit) {
    $text = ''
    if (Test-Path $tracePath) { $text = [System.IO.File]::ReadAllText($tracePath, $utf8NoBom) }

    # ["be",nodes,optimal,upperBound,lowerBound,seconds,cpuSeconds]
    $status = 'UNKNOWN'
    $value  = $null
    $nodes  = $null
    $seconds = $null
    $cpuSeconds = $null
    if ($text -match '(?m)^\["be",(\d+),(true|false),([^,]+),[^,]+,([^,]+),([^,\]]+)\]') {
        $nodes   = [int]$Matches[1]
        $status  = if ($Matches[2] -eq 'true') { 'PROVED' } else { 'NOT_PROVED' }
        $value   = $Matches[3]
        $seconds = Get-InvariantDouble $Matches[4]
        $cpuSeconds = Get-InvariantDouble $Matches[5]
    }

    $iterations = $null
    if ($text -match '\["GLOBAL","SolveRelaxation",(\d+)') { $iterations = [int]$Matches[1] }

    $info = [ordered]@{}
    if ($case.PSObject.Properties['label']) { $info.label = $case.label }
    $info.executionSeconds = $seconds
    $info.cpuSeconds       = $cpuSeconds
    $info.date             = Get-Date -Format 's'
    $info.commit           = $commit
    if ($text -match '(?m)^\["vr","([^"]+)"\]') { $info.version = $Matches[1] }

    return [ordered]@{
        instance   = [System.IO.Path]::GetFileNameWithoutExtension($case.instance)
        config     = [System.IO.Path]::GetFileNameWithoutExtension($case.config)
        exitCode   = $exitCode
        status     = $status
        value      = $value
        nodes      = $nodes
        iterations = $iterations
        info       = $info
    }
}

function Write-Lines([string]$path, [string[]]$lines) {
    [System.IO.File]::WriteAllLines($path, $lines, $utf8NoBom)
}

# Returns $null when both files are equal, otherwise a short description of the first difference.
function Compare-NormalizedFile([string]$referencePath, [string]$actualPath) {
    if (-not (Test-Path $referencePath)) { return 'missing reference' }
    if (-not (Test-Path $actualPath))    { return 'missing output' }

    $expected = [System.IO.File]::ReadAllLines($referencePath, $utf8NoBom)
    $actual   = [System.IO.File]::ReadAllLines($actualPath, $utf8NoBom)
    $count = [Math]::Min($expected.Length, $actual.Length)
    for ($i = 0; $i -lt $count; $i++) {
        if ($expected[$i] -ne $actual[$i]) { return "line $($i + 1)" }
    }
    if ($expected.Length -ne $actual.Length) {
        return "length $($expected.Length) vs $($actual.Length)"
    }
    return $null
}

# Reads a summary without its info block.
function Get-ComparableSummary([string]$path) {
    $summary = [System.IO.File]::ReadAllText($path, $utf8NoBom) | ConvertFrom-Json
    $summary.PSObject.Properties.Remove('info')
    return $summary
}

# Like Compare-NormalizedFile, but for summaries: compares the fields outside the info block.
function Compare-Summary([string]$referencePath, [string]$actualPath) {
    if (-not (Test-Path $referencePath)) { return 'missing reference' }
    if (-not (Test-Path $actualPath))    { return 'missing output' }

    $expected = Get-ComparableSummary $referencePath
    $actual   = Get-ComparableSummary $actualPath
    $fields = @($expected.PSObject.Properties.Name) + @($actual.PSObject.Properties.Name) | Select-Object -Unique
    foreach ($field in $fields) {
        $expectedValue = $null
        $actualValue   = $null
        if ($expected.PSObject.Properties[$field]) { $expectedValue = $expected.$field }
        if ($actual.PSObject.Properties[$field])   { $actualValue   = $actual.$field }
        if ($expectedValue -ne $actualValue) { return "field $field" }
    }
    return $null
}

# Reads the nodes of a tree file as JSON strings, without their run times.
function Get-ComparableTreeNodes([string]$path) {
    $tree = [System.IO.File]::ReadAllText($path, $utf8NoBom) | ConvertFrom-Json
    $nodes = @()
    foreach ($node in $tree.nodes) {
        $node.PSObject.Properties.Remove('runTime')
        $nodes += ($node | ConvertTo-Json -Depth 5 -Compress)
    }
    return ,$nodes
}

# Like Compare-Summary, but for trees: compares the header and each node, ignoring run times.
function Compare-Tree([string]$referencePath, [string]$actualPath) {
    if (-not (Test-Path $referencePath)) { return 'missing reference' }
    if (-not (Test-Path $actualPath))    { return 'missing output' }

    $expectedHeader = [System.IO.File]::ReadAllText($referencePath, $utf8NoBom) | ConvertFrom-Json
    $actualHeader   = [System.IO.File]::ReadAllText($actualPath, $utf8NoBom) | ConvertFrom-Json
    if ($expectedHeader.instance -ne $actualHeader.instance) { return 'field instance' }
    if ($expectedHeader.search -ne $actualHeader.search)     { return 'field search' }

    $expected = Get-ComparableTreeNodes $referencePath
    $actual   = Get-ComparableTreeNodes $actualPath
    $count = [Math]::Min($expected.Length, $actual.Length)
    for ($i = 0; $i -lt $count; $i++) {
        if ($expected[$i] -ne $actual[$i]) { return "node $i" }
    }
    if ($expected.Length -ne $actual.Length) {
        return "nodes $($expected.Length) vs $($actual.Length)"
    }
    return $null
}

# Runs one case with the given executable in <outputRoot>\<case>.
function Invoke-Case($case, [string]$executable, [string]$outputRoot, [string]$commit) {
    $runDir = Join-Path $outputRoot $case.name
    if (Test-Path $runDir) { Remove-Item $runDir -Recurse -Force }
    New-Item -ItemType Directory -Path $runDir | Out-Null

    $instancePath = Join-Path $instancesDir $case.instance
    $configPath   = Join-Path $configsDir $case.config
    $stdoutRaw    = Join-Path $runDir 'stdout.raw.log'
    $stderrRaw    = Join-Path $runDir 'stderr.raw.log'
    $trace        = Join-Path $runDir 'trace.jsonl'

    $arguments = @("`"$instancePath`"", "`"$configPath`"", '--sol', 'solution.json', '--tree', 'tree.json', '--trace', 'trace.jsonl')
    if ($case.PSObject.Properties['set']) {
        foreach ($assignment in $case.set) { $arguments += @('--set', $assignment) }
    }

    $process = Start-Process -FilePath $executable `
        -ArgumentList $arguments `
        -WorkingDirectory $runDir `
        -RedirectStandardOutput $stdoutRaw `
        -RedirectStandardError $stderrRaw `
        -NoNewWindow -Wait -PassThru

    if (Test-Path $trace) { Write-Lines (Join-Path $runDir 'trace.txt') (Get-NormalizedTrace $trace) }

    $summary = Get-Summary $case $trace $process.ExitCode $commit
    Write-Lines (Join-Path $runDir 'summary.json') @(($summary | ConvertTo-Json))

    return [pscustomobject]@{ RunDir = $runDir; Summary = $summary }
}

# Copies the compared outputs of a run into a reference folder.
function Save-Reference([string]$runDir, [string]$refDir) {
    New-Item -ItemType Directory -Path $refDir -Force | Out-Null
    foreach ($f in $comparedFiles) {
        $source = Join-Path $runDir $f
        if (Test-Path $source) { Copy-Item $source (Join-Path $refDir $f) }
    }
}

function Find-MSBuild {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { throw "vswhere not found: $vswhere" }
    $msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' |
        Select-Object -First 1
    if (-not $msbuild) { throw 'MSBuild not found.' }
    return $msbuild
}

function Find-LatestWindowsSdk {
    $includeDir = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Include'
    $latest = Get-ChildItem -Path $includeDir -Directory |
        Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
        Sort-Object { [version]$_.Name } -Descending |
        Select-Object -First 1
    if (-not $latest) { throw "No Windows SDK found in $includeDir" }
    return $latest.Name
}

# Extracts the commit into <workDir>\src, builds it (Release x64) and returns the executable path.
function Build-Commit([string]$commit, [string]$workDir) {
    $sha = (& git -C $repoRoot rev-parse --verify "$commit^{commit}")
    if ($LASTEXITCODE -ne 0 -or -not $sha) { throw "Invalid commit: $commit" }

    $srcDir  = Join-Path $workDir 'src'
    $zipPath = Join-Path $workDir 'src.zip'
    & git -C $repoRoot archive --format=zip -o $zipPath $sha
    if ($LASTEXITCODE -ne 0) { throw "git archive failed for $commit" }
    Expand-Archive -Path $zipPath -DestinationPath $srcDir
    Remove-Item $zipPath -Force

    $sdk = $WindowsSdkVersion
    if (-not $sdk) { $sdk = Find-LatestWindowsSdk }

    $project = Join-Path $srcDir 'VSFiles\Mestrado.vcxproj'
    $outDir  = Join-Path $workDir 'build\out\'
    $intDir  = Join-Path $workDir 'build\obj\'

    Write-Host "Building $commit ($sha) with Windows SDK $sdk ..."
    $msbuild = Find-MSBuild
    $buildLog = & $msbuild $project /t:Build /p:Configuration=Release /p:Platform=x64 `
        "/p:WindowsTargetPlatformVersion=$sdk" "/p:OutDir=$outDir" "/p:IntDir=$intDir" /m /nologo /v:m
    if ($LASTEXITCODE -ne 0) {
        $buildLog | Write-Host
        throw "Build failed for $commit"
    }

    $baselineExe = Join-Path $outDir 'Mestrado.exe'
    if (-not (Test-Path $baselineExe)) { throw "Executable not found after build: $baselineExe" }
    return [pscustomobject]@{ Sha = $sha; Exe = $baselineExe }
}

# ------------------------------------------------------------
# Main
# ------------------------------------------------------------

$casesPath = $CasesFile
if (-not [System.IO.Path]::IsPathRooted($casesPath)) { $casesPath = Join-Path $root $casesPath }
if (-not (Test-Path $casesPath)) { throw "Cases file not found: $casesPath" }
$cases = (Get-Content -Raw -Encoding UTF8 -Path $casesPath | ConvertFrom-Json).cases
if ($Case) {
    $unknown = $Case | Where-Object { $cases.name -notcontains $_ }
    if ($unknown) { throw "Unknown case(s): $($unknown -join ', ')" }
    $cases = $cases | Where-Object { $Case -contains $_.name }
}
if ($First -gt 0) {
    $cases = @($cases | Select-Object -First $First)
}

$tempDir = $null
$failed = $false

try {
    $baselineDir = $referencesDir
    $baselineLabel = 'stored references'

    if ($BaselineCommit) {
        $tempDir = Join-Path ([System.IO.Path]::GetTempPath()) ('lrp-regression-' + [guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $tempDir | Out-Null

        $baseline = Build-Commit $BaselineCommit $tempDir
        $baselineDir = Join-Path $tempDir 'references'
        $baselineOutput = Join-Path $tempDir 'output'
        $baselineLabel = "commit $BaselineCommit ($($baseline.Sha))"

        foreach ($c in $cases) {
            Write-Host "Running baseline $($c.name) ..."
            $run = Invoke-Case $c $baseline.Exe $baselineOutput ($baseline.Sha.Substring(0, 7))
            Save-Reference $run.RunDir (Join-Path $baselineDir $c.name)
        }
    }

    if ($UpdateReferences) {
        foreach ($c in $cases) {
            $refDir = Join-Path $referencesDir $c.name
            if (Test-Path $refDir) { Remove-Item $refDir -Recurse -Force }
        }
    }

    $candidateCommit = Get-WorkingTreeCommit
    $rows = @()

    foreach ($c in $cases) {
        Write-Host "Running $($c.name) ..."
        $run = Invoke-Case $c $exePath $outputDir $candidateCommit
        $result = 'EQUAL'

        if ($UpdateReferences) {
            Save-Reference $run.RunDir (Join-Path $referencesDir $c.name)
            $result = 'UPDATED'
        }
        else {
            $refDir = Join-Path $baselineDir $c.name
            $differences = @()
            foreach ($f in $comparedFiles) {
                $comparer = switch ($f) { 'summary.json' { 'Compare-Summary' } 'tree.json' { 'Compare-Tree' } default { 'Compare-NormalizedFile' } }
                $diff = & $comparer (Join-Path $refDir $f) (Join-Path $run.RunDir $f)
                if ($diff) { $differences += "$f ($diff)" }
            }
            if ($differences.Count -gt 0) {
                $result = 'DIFFERENT: ' + ($differences -join '; ')
                $failed = $true
            }
        }
        # The normalized trace is only needed for the comparison; trace.jsonl keeps everything.
        Remove-Item (Join-Path $run.RunDir 'trace.txt') -ErrorAction SilentlyContinue

        $s = $run.Summary
        $rows += [pscustomobject]@{
            Case       = $c.name
            Exit       = $s.exitCode
            Status     = $s.status
            Value      = $s.value
            Nodes      = $s.nodes
            Iterations = $s.iterations
            Result     = $result
        }
    }

    Write-Host ''
    if ($UpdateReferences) {
        Write-Host "References updated from: $exePath"
    }
    else {
        Write-Host "Baseline : $baselineLabel"
        Write-Host "Candidate: $exePath"
    }
    $rows | Format-Table -AutoSize | Out-String -Width 4096 | Write-Host
}
finally {
    if ($tempDir -and (Test-Path $tempDir)) {
        Remove-Item $tempDir -Recurse -Force
    }
}

if ($failed) { exit 1 }
exit 0
