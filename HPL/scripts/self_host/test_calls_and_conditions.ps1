param([ValidateRange(1, 1800)][int]$TimeoutSeconds = 120)

$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Richiesto PowerShell 7.' }
. (Join-Path $PSScriptRoot 'process_runner.ps1')
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$context = @{
    Compiler = Join-Path $root 'build/hplc_self.exe'
    Options = @{ Root = $root; TimeoutSeconds = $TimeoutSeconds }
    Output = Join-Path $root "build/calls_$([guid]::NewGuid().ToString('N'))"
}
$cases = @(
    ,@('function void prova(int numero) {} int main() { prova(); return 0; }', 'prova', 'E0214 argomenti attesi 1, ottenuti 0', 'Controlla il nome della funzione e gli argomenti della chiamata.')
    ,@('function void prova() {} int main() { prova(1); return 0; }', 'prova', 'E0214 argomenti attesi 0, ottenuti 1', 'Controlla il nome della funzione e gli argomenti della chiamata.')
    ,@('int main() { assente(); return 0; }', 'assente', 'E0213 funzione non definita', 'Controlla il nome della funzione e gli argomenti della chiamata.')
    ,@('function void prova(bool pronto) {} int main() { prova(1); return 0; }', '1', 'E0215 tipo atteso bool, ottenuto int', 'Usa un valore del tipo richiesto o una conversione esplicita.')
    ,@('function void prova(int numero, string testo) {} int main() { prova(1, false); return 0; }', 'false', 'E0215 tipo atteso string, ottenuto bool', 'Usa un valore del tipo richiesto o una conversione esplicita.')
    ,@('function void prova(&int numero) {} int main() { prova(1); return 0; }', '1', 'E0215 tipo atteso ref:int, ottenuto int', 'Usa un valore del tipo richiesto o una conversione esplicita.')
    ,@('int main() { if (1) {} return 0; }', '1', 'E0207 la condizione richiede bool, ottenuto int', 'Usa un valore bool oppure un confronto.')
    ,@('int main() { while ("testo") {} return 0; }', '"testo"', 'E0207 la condizione richiede bool, ottenuto string', 'Usa un valore bool oppure un confronto.')
    ,@('int main() { for (int numero = 0; 1; numero++) {} return 0; }', '1', 'E0207 la condizione richiede bool, ottenuto int', 'Usa un valore bool oppure un confronto.')
)

$cases += ,@('int main() { if (false) { int numero = "testo"; } return 0; }', '"testo"', 'E0215 tipo atteso int, ottenuto string', 'Usa un valore del tipo richiesto o una conversione esplicita.')
$cases += ,@('int main() { if (true) {} else { assente(); } return 0; }', 'assente', 'E0213 funzione non definita', 'Controlla il nome della funzione e gli argomenti della chiamata.')
$cases += ,@('int main() { if (true) {} else if (1) {} return 0; }', '1', 'E0207 la condizione richiede bool, ottenuto int', 'Usa un valore bool oppure un confronto.')
$cases += ,@('int main() { if (false) { return "testo"; } return 0; }', '"testo"', 'E0215 tipo atteso int, ottenuto string', 'Usa un valore del tipo richiesto o una conversione esplicita.')
$cases += ,@('int main() { if (false) { while (1) {} } return 0; }', '1', 'E0207 la condizione richiede bool, ottenuto int', 'Usa un valore bool oppure un confronto.')
$cases += ,@('function void prova(int numero) {} int main() { if (false) { prova(); } return 0; }', 'prova', 'E0214 argomenti attesi 1, ottenuti 0', 'Controlla il nome della funzione e gli argomenti della chiamata.')

# ====== Test-RejectedCallOrCondition ====== #
function Test-RejectedCallOrCondition($Case, $Context) {
    $source = $Case[0]
    $path = Join-Path $Context.Output 'rejected.hpl'
    [System.IO.File]::WriteAllText($path, $source)
    $position = $source.LastIndexOf([string]$Case[1], [System.StringComparison]::Ordinal)
    $column = $position + 1
    $pointer = (' ' * $position) + ('^' * $Case[1].Length)
    $expected = "HPLC_ERR L1:$column $($Case[2]) (trovato '$($Case[1])')`n$($Case[3])`n$source`n$pointer`nCompilazione fallita: 1 errori"
    $result = Invoke-CheckedProcess $Context.Compiler @('check', $path) $Context.Options
    $actual = ($result.Stdout + $result.Stderr).Replace("`r`n", "`n").TrimEnd()
    if ($result.ExitCode -ne 1 -or $actual -cne $expected) { throw "Diagnostica inattesa`n$actual`nAttesa`n$expected" }
    $executable = Join-Path $Context.Output 'rejected.exe'
    $result = Invoke-CheckedProcess $Context.Compiler @('build', $path, $executable) $Context.Options
    if ($result.ExitCode -ne 1 -or (Test-Path -LiteralPath $executable)) { throw 'Build deve fallire' }
}

# ====== Test-SelectedBranchMove ====== #
function Test-SelectedBranchMove($Context) {
    $source = 'int main() { buffer memoria = buffer_new(1); if (true) { buffer spostata = memoria; } buffer_len(&memoria); return 0; }'
    $path = Join-Path $Context.Output 'selected_move.hpl'
    [IO.File]::WriteAllText($path, $source)
    $column = $source.LastIndexOf('memoria', [StringComparison]::Ordinal) + 1
    $expected = "HPLC_ERR L1:$column use-after-move: memoria (trovato 'memoria')`nCompilazione fallita: 1 errori"
    $result = Invoke-CheckedProcess $Context.Compiler @('check', $path) $Context.Options
    $actual = ($result.Stdout + $result.Stderr).Replace("`r`n", "`n").TrimEnd()
    if ($result.ExitCode -ne 1 -or $actual -cne $expected) { throw "Move del ramo selezionato perso: $actual" }
    $executable = Join-Path $Context.Output 'selected_move.exe'
    $result = Invoke-CheckedProcess $Context.Compiler @('build', $path, $executable) $Context.Options
    if ($result.ExitCode -ne 1 -or (Test-Path -LiteralPath $executable)) { throw 'Build deve rifiutare use-after-move' }
}

$null = New-Item -ItemType Directory -Path $context.Output
try {
    foreach ($case in $cases) { Test-RejectedCallOrCondition $case $context }
    Test-SelectedBranchMove $context
    $source = 'int main() { int numero = conta(4); aggiorna(&let numero); alias(&numero); buffer memoria = buffer_new(1); if (false) { buffer scartata = memoria; } buffer_set(&let memoria, 0, 9); buffer altra = buffer_new(1); if (true) { buffer prima = altra; } else { buffer seconda = altra; } decimale(1.5); if (numero == 11) { print("%d\n", numero); } while (false) {} for (int indice = 0; indice < 1; indice++) {} return 0; } function conta(int numero): int { if (numero == 0) { return 0; } return numero + conta(numero - 1); } function void aggiorna(&let int numero) { let numero = numero + 1; }'
    $source += ' function void alias(&int numero: i32) {} function void decimale(float numero) { print("%.1f ", numero); }'
    $path = Join-Path $context.Output 'accepted.hpl'
    [System.IO.File]::WriteAllText($path, $source)
    $executable = Join-Path $context.Output 'accepted.exe'
    $result = Invoke-CheckedProcess $context.Compiler @('build', $path, $executable) $context.Options
    Assert-BuildResult $result $executable
    $result = Invoke-CheckedProcess $executable @() $context.Options
    if ($result.ExitCode -ne 0 -or $result.Stdout.Replace("`r`n", "`n") -cne "1.5 11`n") { throw 'Chiamate valide errate' }
    Write-Host "PASS chiamate/condizioni: $($cases.Count) negativi e 1 move selezionato check/build, ricorsione, forward call e prestito mutabile"
} finally {
    $resolvedOutput = [System.IO.Path]::GetFullPath($context.Output)
    $buildRoot = [System.IO.Path]::GetFullPath((Join-Path $root 'build')) + [System.IO.Path]::DirectorySeparatorChar
    if (-not $resolvedOutput.StartsWith($buildRoot, [System.StringComparison]::OrdinalIgnoreCase)) { throw 'Pulizia esterna a build' }
    Remove-Item -LiteralPath $resolvedOutput -Recurse -Force
}
