param([ValidateRange(1, 1800)][int]$TimeoutSeconds = 120)

$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Richiesto PowerShell 7.' }
. (Join-Path $PSScriptRoot 'process_runner.ps1')
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$compiler = Join-Path $root 'build/hplc_self.exe'
$options = @{ Root = $root; TimeoutSeconds = $TimeoutSeconds }
$output = Join-Path $root "build/assignment_$([guid]::NewGuid().ToString('N'))"
$null = New-Item -ItemType Directory -Path $output
$negativeCases = @(
    ,@('int numero = "testo";', 'int', 'string', '"testo"')
    ,@('bool pronto = 1;', 'bool', 'int', '1')
    ,@('string testo = true;', 'string', 'bool', 'true')
    ,@('double numero = "testo";', 'double', 'string', '"testo"')
    ,@('buffer memoria = 1;', 'buffer', 'int', '1')
    ,@('int numero = 0; let numero = "testo";', 'int', 'string', '"testo"')
    ,@('bool pronto = false; let pronto = 1;', 'bool', 'int', '1')
    ,@('string testo = ""; let testo = false;', 'string', 'bool', 'false')
    ,@('int numeri[2] = [1, "testo"];', 'int', 'string', '"testo"')
    ,@('int numeri[2] = ["testo"; 2];', 'int', 'string', '"testo"')
    ,@('int numeri[2] = [1, 2]; let numeri[0] = "testo";', 'int', 'string', '"testo"')
    ,@('Punto punto = Punto(1); let punto.numero = "testo";', 'int', 'string', '"testo"')
    ,@('list<int> numeri = list_new(); list<string> testi = list_new(); let numeri = testi;', 'list<int>', 'list<string>', 'testi')
    ,@('list<int> numeri = list_new(); list_push(&let numeri, 1); let numeri[0] = "testo";', 'int', 'string', '"testo"')
    ,@('Punto punto = Punto(1); let punto = 1;', 'Punto', 'int', '1')
    ,@('Stato stato = Stato.Pronto; let stato = 1;', 'Stato', 'int', '1')
)
$prefix = 'struct Punto { int numero; } enum Stato { Pronto, } int main() { '
$suffix = ' return 0; }'

# ====== Test-RejectedAssignment ====== #
function Test-RejectedAssignment($Case, $Context) {
    $source = $Context.Prefix + $Case[0] + $Context.Suffix
    $sourcePath = Join-Path $Context.Output 'rejected.hpl'
    [System.IO.File]::WriteAllText($sourcePath, $source)
    $result = Invoke-CheckedProcess $Context.Compiler @('check', $sourcePath) $Context.Options
    $position = $source.LastIndexOf([string]$Case[3], [System.StringComparison]::Ordinal)
    if ($position -lt 0) { throw "Token assente '$($Case[3])' in '$source'" }
    $column = $position + 1
    $pointer = (' ' * $position) + ('^' * $Case[3].Length)
    $expected = "HPLC_ERR L1:$column E0215 tipo atteso $($Case[1]), ottenuto $($Case[2]) (trovato '$($Case[3])')`n"
    $expected += "Usa un valore del tipo richiesto o una conversione esplicita.`n$source`n$pointer`nCompilazione fallita: 1 errori"
    $actual = ($result.Stdout + $result.Stderr).Replace("`r`n", "`n").TrimEnd()
    if ($result.ExitCode -ne 1 -or $actual -cne $expected) {
        throw "Diagnostica inattesa per $($Case[0])`nAttesa:`n$expected`nOttenuta:`n$actual"
    }
    $executable = Join-Path $Context.Output 'rejected.exe'
    $result = Invoke-CheckedProcess $Context.Compiler @('build', $sourcePath, $executable) $Context.Options
    if ($result.ExitCode -ne 1 -or (Test-Path -LiteralPath $executable)) {
        throw 'Build deve rifiutare assegnazioni incompatibili senza produrre un eseguibile'
    }
}

$context = @{ Prefix = $prefix; Suffix = $suffix; Output = $output; Compiler = $compiler; Options = $options }
try {
    foreach ($case in $negativeCases) { Test-RejectedAssignment $case $context }
    $valid = 'int numero = 1; let numero = 2; bool pronto = true; let pronto = false; string testo = "uno"; let testo = "due"; list<string> testi = list_new(); Punto punto = Punto(1); let punto.numero = 2; Stato stato = Stato.Pronto; int numeri[2] = [1, 2]; let numeri[0] = 3;'
    $sourcePath = Join-Path $output 'accepted.hpl'
    $valid += ' print("%d %d %s %d %d %d\n", numero, pronto, testo, list_len(&testi), punto.numero, numeri[0]);'
    [System.IO.File]::WriteAllText($sourcePath, $prefix + $valid + $suffix)
    $executable = Join-Path $output 'accepted.exe'
    $result = Invoke-CheckedProcess $compiler @('build', $sourcePath, $executable) $options
    Assert-BuildResult $result $executable
    $result = Invoke-CheckedProcess $executable @() $options
    if ($result.ExitCode -ne 0 -or $result.Stdout.Replace("`r`n", "`n") -cne "2 0 due 0 2 3`n") {
        throw 'Programma valido fallito o valori assegnati errati'
    }
    [System.IO.File]::WriteAllText($sourcePath, 'int main() { bool pronto = assente; return 0; }')
    $result = Invoke-CheckedProcess $compiler @('check', $sourcePath) $options
    if ($result.ExitCode -ne 1 -or ($result.Stdout + $result.Stderr).Contains('E0215')) {
        throw 'Errore a cascata dopo identificatore assente'
    }
    Write-Host "PASS $($negativeCases.Count) diagnostiche esatte, 1 build/run valido, 1 soppressione cascata"
} finally {
    $resolvedOutput = [System.IO.Path]::GetFullPath($output)
    $buildRoot = [System.IO.Path]::GetFullPath((Join-Path $root 'build')) + [System.IO.Path]::DirectorySeparatorChar
    if (-not $resolvedOutput.StartsWith($buildRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Percorso di pulizia esterno a build: $resolvedOutput"
    }
    Remove-Item -LiteralPath $resolvedOutput -Recurse -Force
}
