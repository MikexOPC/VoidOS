param([ValidateRange(1, 1800)][int]$TimeoutSeconds = 120)

$ErrorActionPreference = 'Stop'
$repository = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
. (Join-Path $repository 'scripts/self_host/process_runner.ps1')
$options = @{ Root = $repository; TimeoutSeconds = $TimeoutSeconds }
$directory = Join-Path $repository "build/measure_ui_$([guid]::NewGuid().ToString('N'))"
$null = New-Item -ItemType Directory -Path $directory
$results = [Collections.Generic.List[object]]::new()

# ====== Measure-ComponentCheck ====== #
function Measure-ComponentCheck($Compiler, $Context) {
    $durations = @()
    foreach ($iteration in 1..3) {
        $timer = [Diagnostics.Stopwatch]::StartNew()
        $result = Invoke-CheckedProcess $Compiler @('check', $Context.Source) $Context.Options
        $timer.Stop()
        if ($result.ExitCode -ne 0) { throw "Misura UI fallita: $($result.Stdout)$($result.Stderr)" }
        $durations += $timer.Elapsed.TotalMilliseconds
    }
    return @{ CompilerSha256 = (Get-FileHash -LiteralPath $Compiler -Algorithm SHA256).Hash; Compiler = $Compiler; Instances = $Context.Instances; Milliseconds = $durations; MedianMilliseconds = ($durations | Sort-Object)[1] }
}

try {
    foreach ($count in @(1, 5, 20)) {
        $instances = (0..($count - 1) | ForEach-Object { "Panel panel_$_ {}" }) -join ' '
        $source = 'public component Panel { Text { text: "Test"; height: 10px; } } int main() { window("Benchmark", 400, 300) { ' + $instances + ' } return 0; }'
        $path = Join-Path $directory 'main.hpl'
        [IO.File]::WriteAllText($path, $source)
        $context = @{ Source = $path; Instances = $count; Options = $options }
        foreach ($relative in @('target/debug/hplc.exe', 'build/hplc_self.exe')) {
            $measurement = Measure-ComponentCheck (Join-Path $repository $relative) $context
            $results.Add($measurement)
            Write-Host "$relative, $count istanze: $($measurement.MedianMilliseconds.ToString('F2')) ms"
        }
    }
    $destinationDirectory = Join-Path $repository 'benchmarks/results/user_interface'
    $null = New-Item -ItemType Directory -Path $destinationDirectory -Force
    $destination = Join-Path $destinationDirectory ([DateTime]::UtcNow.ToString('yyyyMMdd_HHmmss') + '_components.json')
    $report = @{ DateUtc = [DateTime]::UtcNow.ToString('o'); Scope = 'Check inclusivo di avvio processo, tre ripetizioni, prima baseline UI'; Results = $results.ToArray() }
    [IO.File]::WriteAllText($destination, ($report | ConvertTo-Json -Depth 5))
    Write-Host "Risultati: $destination"
} finally {
    $resolved = [IO.Path]::GetFullPath($directory)
    $boundary = [IO.Path]::GetFullPath((Join-Path $repository 'build')) + [IO.Path]::DirectorySeparatorChar
    if (-not $resolved.StartsWith($boundary, [StringComparison]::OrdinalIgnoreCase)) { throw 'Pulizia esterna a build' }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
