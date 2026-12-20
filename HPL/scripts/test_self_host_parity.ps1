param(
    [ValidateRange(1, 1800)][int]$TimeoutSeconds = 120
)

$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Richiesto PowerShell 7 (pwsh).' }
. (Join-Path $PSScriptRoot 'self_host/process_runner.ps1')
$root = Split-Path -Parent $PSScriptRoot
$options = @{
    Root = $root
    TimeoutSeconds = $TimeoutSeconds
    Output = Join-Path $root "build/parity_$([guid]::NewGuid().ToString('N'))"
}
$compilers = @{
    Stage0 = Join-Path $root 'target/debug/hplc.exe'
    Stage2 = Join-Path $root 'build/hplc_self.exe'
}
foreach ($compiler in $compilers.Values) {
    if (-not (Test-Path -LiteralPath $compiler)) { throw "Compilatore mancante: $compiler" }
}
$examples = @(
    'arrays/array_basics.hpl'
    'structs/struct_basics.hpl'
    'ownership/buffer_basics.hpl'
    'runtime/conversions/integer_conversions.hpl'
    'runtime/first_program.hpl'
    'modules/main.hpl'
    'semantic_analysis/boolean_conditions.hpl'
    'semantic_analysis/variable_scopes.hpl'
    'showcase/full_language_tour.hpl'
)
$stopwatch = [System.Diagnostics.Stopwatch]::StartNew()
$null = New-Item -ItemType Directory -Path $options.Output
try {
    Test-ExampleChecks $compilers.Stage2 $options
    foreach ($example in $examples) { Test-DifferentialExample $example $compilers $options }
    foreach ($example in @('first_window', 'agent_layout')) {
        Test-HeadlessExample $example $compilers.Stage2 $options
    }
    & (Join-Path $PSScriptRoot 'self_host/test_assignment_types.ps1') -TimeoutSeconds $TimeoutSeconds
    & (Join-Path $PSScriptRoot 'self_host/test_return_types.ps1') -TimeoutSeconds $TimeoutSeconds
    & (Join-Path $PSScriptRoot 'self_host/test_calls_and_conditions.ps1') -TimeoutSeconds $TimeoutSeconds
    & (Join-Path $PSScriptRoot 'ui/test_components.ps1') -TimeoutSeconds $TimeoutSeconds
    Write-Host "Parita completata: $($examples.Count)/$($examples.Count) MATCH, 2/2 UI in $($stopwatch.Elapsed.TotalSeconds.ToString('F2'))s"
} finally {
    $resolvedOutput = [System.IO.Path]::GetFullPath($options.Output)
    $buildRoot = [System.IO.Path]::GetFullPath((Join-Path $root 'build')) + [System.IO.Path]::DirectorySeparatorChar
    if (-not $resolvedOutput.StartsWith($buildRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Percorso di pulizia esterno a build: $resolvedOutput"
    }
    Remove-Item -LiteralPath $resolvedOutput -Recurse -Force
}
