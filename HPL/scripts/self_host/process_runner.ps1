# ====== Invoke-CheckedProcess ====== #
function Invoke-CheckedProcess($Executable, $Arguments, $Options) {
    $start = [System.Diagnostics.ProcessStartInfo]::new()
    $start.FileName = $Executable
    $start.WorkingDirectory = $Options.Root
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    $start.RedirectStandardInput = $true
    foreach ($argument in $Arguments) { $start.ArgumentList.Add($argument) }
    $start.Environment['HPL_UI_HEADLESS_FRAMES'] = '5'
    $process = [System.Diagnostics.Process]::new()
    $process.StartInfo = $start
    try { return Read-ProcessResult $process $Options }
    finally { $process.Dispose() }
}

# ====== Read-ProcessResult ====== #
function Read-ProcessResult($Process, $Options) {
    $null = $Process.Start()
    $Process.StandardInput.Close()
    $stdout = $Process.StandardOutput.ReadToEndAsync()
    $stderr = $Process.StandardError.ReadToEndAsync()
    if (-not $Process.WaitForExit($Options.TimeoutSeconds * 1000)) {
        $Process.Kill($true)
        $Process.WaitForExit()
        throw "Timeout ($($Options.TimeoutSeconds)s): $($Process.StartInfo.FileName)"
    }
    return [pscustomobject]@{
        ExitCode = $Process.ExitCode
        Stdout = $stdout.GetAwaiter().GetResult()
        Stderr = $stderr.GetAwaiter().GetResult()
    }
}

# ====== Assert-BuildResult ====== #
function Assert-BuildResult($Result, $OutputPath) {
    if ($Result.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $OutputPath)) {
        throw "Build fallita: $OutputPath`n$($Result.Stdout)$($Result.Stderr)"
    }
}

# ====== Test-ExampleChecks ====== #
function Test-ExampleChecks($Compiler, $Options) {
    $examples = Get-ChildItem (Join-Path $Options.Root 'examples') -Filter '*.hpl' -Recurse |
        Sort-Object FullName
    $negative = Join-Path $Options.Root 'examples/ownership/use_after_move.hpl'
    foreach ($example in $examples) {
        $result = Invoke-CheckedProcess $Compiler @('check', $example.FullName) $Options
        $isNegative = $example.FullName -eq $negative
        $isValid = $result.ExitCode -eq 0
        if ($isNegative) {
            $diagnostic = ($result.Stdout + $result.Stderr).Replace("`r`n", "`n").Trim()
            $expected = "HPLC_ERR L7:31 use-after-move: dati (trovato 'dati')`nCompilazione fallita: 1 errori"
            $isValid = $result.ExitCode -eq 1 -and $diagnostic -ceq $expected
        }
        if (-not $isValid) { throw "Check inatteso: $($example.FullName)`n$($result.Stdout)$($result.Stderr)" }
    }
    Write-Host "Check: $($examples.Count)/$($examples.Count) (incluso negativo ownership)"
}

# ====== Test-DifferentialExample ====== #
function Test-DifferentialExample($Example, $Compilers, $Options) {
    $source = Join-Path $Options.Root "examples/$Example"
    $stage0Output = Join-Path $Options.Output 'stage0.exe'
    $stage2Output = Join-Path $Options.Output 'stage2.exe'
    $result = Invoke-CheckedProcess $Compilers.Stage0 @('build', $source, '-o', $stage0Output) $Options
    Assert-BuildResult $result $stage0Output
    $result = Invoke-CheckedProcess $Compilers.Stage2 @('build', $source, $stage2Output) $Options
    Assert-BuildResult $result $stage2Output
    $reference = Invoke-CheckedProcess $stage0Output @() $Options
    $actual = Invoke-CheckedProcess $stage2Output @() $Options
    if ($reference.ExitCode -ne $actual.ExitCode -or $reference.Stdout -cne $actual.Stdout) {
        throw "Differenza in $Example`nStage 0: $($reference | ConvertTo-Json)`nStage 2: $($actual | ConvertTo-Json)"
    }
    Write-Host "MATCH $Example (exit=$($actual.ExitCode))"
}

# ====== Test-HeadlessExample ====== #
function Test-HeadlessExample($Example, $Compiler, $Options) {
    $source = Join-Path $Options.Root "examples/ui/$Example.hpl"
    $output = Join-Path $Options.Output "$Example.exe"
    $result = Invoke-CheckedProcess $Compiler @('build', $source, $output) $Options
    Assert-BuildResult $result $output
    $result = Invoke-CheckedProcess $output @() $Options
    if ($result.ExitCode -ne 0) { throw "UI fallita: $Example`n$($result.Stdout)$($result.Stderr)" }
    Write-Host "UI PASS $Example (5 frame)"
}
