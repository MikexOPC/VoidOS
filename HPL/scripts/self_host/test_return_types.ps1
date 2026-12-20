param([ValidateRange(1, 1800)][int]$TimeoutSeconds = 120)

$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Richiesto PowerShell 7.' }
. (Join-Path $PSScriptRoot 'process_runner.ps1')
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$context = @{
    Compiler = Join-Path $root 'build/hplc_self.exe'
    Options = @{ Root = $root; TimeoutSeconds = $TimeoutSeconds }
    Output = Join-Path $root "build/return_$([guid]::NewGuid().ToString('N'))"
}
$cases = @(
    ,@('function prova(): int { return "testo"; }', '"testo"', 'E0215 tipo atteso int, ottenuto string', 'Usa un valore del tipo richiesto o una conversione esplicita.')
    ,@('function prova(): bool { return 1; }', '1', 'E0215 tipo atteso bool, ottenuto int', 'Usa un valore del tipo richiesto o una conversione esplicita.')
    ,@('function prova(): string { return false; }', 'false', 'E0215 tipo atteso string, ottenuto bool', 'Usa un valore del tipo richiesto o una conversione esplicita.')
    ,@('function void prova() { return 1; }', '1', 'E0209 una funzione void non puo restituire un valore', 'Usa return; oppure dichiara un tipo di risultato.')
    ,@('function prova(): int { return; }', ';', 'E0210 il return richiede un valore', 'Aggiungi un valore del tipo dichiarato dopo return.')
    ,@('function prova(): bool { if (true) { return "testo"; } return false; }', '"testo"', 'E0215 tipo atteso bool, ottenuto string', 'Usa un valore del tipo richiesto o una conversione esplicita.')
    ,@('function void vuota() { return; } function void prova() { return vuota(); }', 'vuota', 'E0209 una funzione void non puo restituire un valore', 'Usa return; oppure dichiara un tipo di risultato.')
    ,@('function void vuota() { return; } function prova(): int { return vuota(); }', 'vuota', 'E0215 tipo atteso int, ottenuto void', 'Usa un valore del tipo richiesto o una conversione esplicita.')
)

# ====== Test-RejectedReturn ====== #
function Test-RejectedReturn($Case, $Context) {
    $source = $Case[0] + ' int main() { return 0; }'
    $path = Join-Path $Context.Output 'rejected.hpl'
    [System.IO.File]::WriteAllText($path, $source)
    $position = $Case[0].LastIndexOf([string]$Case[1], [System.StringComparison]::Ordinal)
    $column = $position + 1
    $pointer = (' ' * $position) + ('^' * $Case[1].Length)
    $expected = "HPLC_ERR L1:$column $($Case[2]) (trovato '$($Case[1])')`n$($Case[3])`n$source`n$pointer`nCompilazione fallita: 1 errori"
    $result = Invoke-CheckedProcess $Context.Compiler @('check', $path) $Context.Options
    $actual = ($result.Stdout + $result.Stderr).Replace("`r`n", "`n").TrimEnd()
    if ($result.ExitCode -ne 1 -or $actual -cne $expected) { throw "Return inatteso`n$actual`nAtteso`n$expected" }
    $executable = Join-Path $Context.Output 'rejected.exe'
    $result = Invoke-CheckedProcess $Context.Compiler @('build', $path, $executable) $Context.Options
    if ($result.ExitCode -ne 1 -or (Test-Path -LiteralPath $executable)) { throw 'Build deve rifiutare il return' }
}

$null = New-Item -ItemType Directory -Path $context.Output
try {
    foreach ($case in $cases) { Test-RejectedReturn $case $context }
    $source = 'function numero(): int { return 7; } function pronto(): bool { return true; } function testo(): string { return "ok"; } function valore(): float { return 1.5; } function void vuota() { return; } int main() { vuota(); print("%d %d %s %.1f\n", numero(), pronto(), testo(), valore()); return 0; }'
    $path = Join-Path $context.Output 'accepted.hpl'
    [System.IO.File]::WriteAllText($path, $source)
    $executable = Join-Path $context.Output 'accepted.exe'
    $result = Invoke-CheckedProcess $context.Compiler @('build', $path, $executable) $context.Options
    Assert-BuildResult $result $executable
    $result = Invoke-CheckedProcess $executable @() $context.Options
    if ($result.ExitCode -ne 0 -or $result.Stdout.Replace("`r`n", "`n") -cne "7 1 ok 1.5`n") { throw 'Risultati validi errati' }
    [System.IO.File]::WriteAllText($path, 'function prova(): bool { return assente; } int main() { return 0; }')
    $result = Invoke-CheckedProcess $context.Compiler @('check', $path) $context.Options
    if ($result.ExitCode -ne 1 -or ($result.Stdout + $result.Stderr).Contains('E0215')) { throw 'Mismatch a cascata' }
    Write-Host "PASS return: $($cases.Count) negativi check/build, 1 build/run, 1 cascata"
} finally {
    $resolvedOutput = [System.IO.Path]::GetFullPath($context.Output)
    $buildRoot = [System.IO.Path]::GetFullPath((Join-Path $root 'build')) + [System.IO.Path]::DirectorySeparatorChar
    if (-not $resolvedOutput.StartsWith($buildRoot, [System.StringComparison]::OrdinalIgnoreCase)) { throw 'Pulizia esterna a build' }
    Remove-Item -LiteralPath $resolvedOutput -Recurse -Force
}
