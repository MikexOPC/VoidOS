param([ValidateRange(1, 1800)][int]$TimeoutSeconds = 120)

$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Richiesto PowerShell 7.' }
$repository = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
. (Join-Path $repository 'scripts/self_host/process_runner.ps1')
$options = @{ Root = $repository; TimeoutSeconds = $TimeoutSeconds }
$directory = Join-Path $repository "build/ui_validation_$([guid]::NewGuid().ToString('N'))"
$null = New-Item -ItemType Directory -Path $directory
$compilers = @(
    @{ Path = Join-Path $repository 'target/debug/hplc.exe'; OutputArgument = @('-o'); Name = 'Stage0' }
    @{ Path = Join-Path $repository 'build/hplc_self.exe'; OutputArgument = @(); Name = 'Self' }
)
$cases = @(
    ,@('public component Panel {} public component Panel {} int main() { return 0; }', 'E1402')
    ,@('public component Panel { Panel nested {} } int main() { window("Test", 320, 200) { Panel panel {} } return 0; }', 'E1402')
    ,@('public component Button {} int main() { return 0; }', 'E1402')
    ,@('int main() { window("Test", 320, 200) { Missing panel {} } return 0; }', 'E1402')
    ,@('int main() { window("Test", 320, 200 -> 0, 1080) {} return 0; }', 'E1403')
    ,@('int main() { window("Test", 320, 200 -> 1920, 4097) {} return 0; }', 'E1403')
    ,@('int main() { window("Test", 0, 200) {} return 0; }', 'E1403')
)

# ====== Test-InvalidUiSource ====== #
function Test-InvalidUiSource($Context, $Case) {
    [IO.File]::WriteAllText($Context.Source, $Case[0])
    $result = Invoke-CheckedProcess $Context.Compiler.Path @('check', $Context.Source) $Context.Options
    if ($result.ExitCode -ne 1 -or -not ($result.Stdout + $result.Stderr).Contains($Case[1])) {
        throw "Diagnostica UI inattesa ($($Context.Compiler.Name)): $($result.Stdout)$($result.Stderr)"
    }
    $arguments = @('build', $Context.Source) + $Context.Compiler.OutputArgument + @($Context.Executable)
    $result = Invoke-CheckedProcess $Context.Compiler.Path $arguments $Context.Options
    if ($result.ExitCode -ne 1 -or (Test-Path -LiteralPath $Context.Executable)) { throw 'Build UI negativa deve fallire' }
}

try {
    foreach ($compiler in $compilers) {
        $context = @{ Compiler = $compiler; Options = $options; Source = Join-Path $directory 'invalid.hpl'; Executable = Join-Path $directory 'invalid.exe' }
        foreach ($case in $cases) { Test-InvalidUiSource $context $case }
        $source = Join-Path $repository 'examples/ui/composition/main.hpl'
        $executable = Join-Path $directory "$($compiler.Name).exe"
        $arguments = @('build', $source) + $compiler.OutputArgument + @($executable)
        $result = Invoke-CheckedProcess $compiler.Path $arguments $options
        Assert-BuildResult $result $executable
        $result = Invoke-CheckedProcess $executable @() $options
        if ($result.ExitCode -ne 0) { throw "UI composta fallita: $($compiler.Name)" }
        Write-Host "PASS UI $($compiler.Name): $($cases.Count) negativi check/build e composizione headless"
    }
} finally {
    $resolved = [IO.Path]::GetFullPath($directory)
    $boundary = [IO.Path]::GetFullPath((Join-Path $repository 'build')) + [IO.Path]::DirectorySeparatorChar
    if (-not $resolved.StartsWith($boundary, [StringComparison]::OrdinalIgnoreCase)) { throw 'Pulizia esterna a build' }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
