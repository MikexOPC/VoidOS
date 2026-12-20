param(
    [Parameter(Mandatory)][string]$Source,
    [string]$Compiler = '',
    [ValidateRange(1, 1800)][int]$TimeoutSeconds = 120
)

$ErrorActionPreference = 'Stop'
if ($PSVersionTable.PSVersion.Major -lt 7) { throw 'Richiesto PowerShell 7 (pwsh).' }
$repository = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$entry = (Resolve-Path -LiteralPath $Source).Path
$project = Split-Path -Parent $entry
if ($Compiler -eq '') { $Compiler = Join-Path $repository 'build/hplc_self.exe' }
$compilerPath = (Resolve-Path -LiteralPath $Compiler).Path
$directory = Join-Path $repository "build/preview_$([guid]::NewGuid().ToString('N'))"
$null = New-Item -ItemType Directory -Path $directory
$application = $null
$applicationExecutable = ''
$lastSnapshot = ''
$generation = 0
$previousControlC = $null
if (-not [Console]::IsInputRedirected) {
    $previousControlC = [Console]::TreatControlCAsInput
    [Console]::TreatControlCAsInput = $true
}

# ====== Test-PreviewStop ====== #
function Test-PreviewStop {
    if ([Console]::IsInputRedirected -or -not [Console]::KeyAvailable) { return $false }
    $key = [Console]::ReadKey($true)
    return $key.Key -eq [ConsoleKey]::Q -or ([int]$key.KeyChar -eq 3)
}

# ====== Read-ProjectSnapshot ====== #
function Read-ProjectSnapshot($Project) {
    $files = Get-ChildItem -LiteralPath $Project -File -Recurse |
        Where-Object { $_.Extension -in @('.hpl', '.hpls') } | Sort-Object FullName
    $fingerprints = foreach ($file in $files) {
        $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
        "$($file.FullName)|$hash"
    }
    return $fingerprints -join "`n"
}

# ====== Invoke-PreviewBuild ====== #
function Invoke-PreviewBuild($Context) {
    $start = [Diagnostics.ProcessStartInfo]::new()
    $start.FileName = $Context.Compiler
    $start.WorkingDirectory = $Context.Repository
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.RedirectStandardOutput = $true
    $start.RedirectStandardError = $true
    foreach ($argument in @('build', $Context.Source, $Context.Executable)) { $start.ArgumentList.Add($argument) }
    $process = [Diagnostics.Process]::new()
    $process.StartInfo = $start
    try { return Read-PreviewBuild $process $Context.TimeoutSeconds }
    finally { $process.Dispose() }
}

# ====== Read-PreviewBuild ====== #
function Read-PreviewBuild($Process, $TimeoutSeconds) {
    $null = $Process.Start()
    $stdout = $Process.StandardOutput.ReadToEndAsync()
    $stderr = $Process.StandardError.ReadToEndAsync()
    if (-not $Process.WaitForExit($TimeoutSeconds * 1000)) {
        $Process.Kill($true)
        $Process.WaitForExit()
        Write-Host 'Timeout della compilazione.'
        return $false
    }
    $compilerOutput = $stdout.GetAwaiter().GetResult() + $stderr.GetAwaiter().GetResult()
    if ($compilerOutput.Trim() -ne '') { Write-Host $compilerOutput.TrimEnd() }
    return $Process.ExitCode -eq 0
}

# ====== Stop-PreviewApplication ====== #
function Stop-PreviewApplication($Application) {
    if ($null -eq $Application) { return }
    if (-not $Application.HasExited) {
        $null = $Application.CloseMainWindow()
        if (-not $Application.WaitForExit(2000)) { $Application.Kill($true); $Application.WaitForExit() }
    }
    $Application.Dispose()
}

# ====== Remove-PreviewOutput ====== #
function Remove-PreviewOutput($Executable, $Directory) {
    if ($Executable -eq '') { return }
    $resolved = [IO.Path]::GetFullPath($Executable)
    $boundary = [IO.Path]::GetFullPath($Directory) + [IO.Path]::DirectorySeparatorChar
    if (-not $resolved.StartsWith($boundary, [StringComparison]::OrdinalIgnoreCase)) { throw 'Output esterno alla directory di anteprima.' }
    foreach ($path in @($resolved, "$resolved.ll")) {
        if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path -Force }
    }
}

Write-Host "Anteprima di $entry. Salva i file .hpl/.hpls per aggiornare. Q o Ctrl+C terminano."
try {
    while ($true) {
        if (Test-PreviewStop) { break }
        try { $snapshot = Read-ProjectSnapshot $project }
        catch [System.IO.IOException], [System.Management.Automation.ItemNotFoundException] { Start-Sleep -Milliseconds 500; continue }
        if ($snapshot -eq $lastSnapshot) { Start-Sleep -Milliseconds 500; continue }
        Start-Sleep -Milliseconds 300
        try { $stableSnapshot = Read-ProjectSnapshot $project }
        catch [System.IO.IOException], [System.Management.Automation.ItemNotFoundException] { continue }
        if ($stableSnapshot -ne $snapshot) { continue }
        $lastSnapshot = $snapshot
        $generation++
        $executable = Join-Path $directory "preview_$generation.exe"
        $context = @{ Compiler = $compilerPath; Repository = $repository; Source = $entry; Executable = $executable; TimeoutSeconds = $TimeoutSeconds }
        if (-not (Invoke-PreviewBuild $context)) { Remove-PreviewOutput $executable $directory; continue }
        if (-not (Test-Path -LiteralPath $executable)) { throw "Il compilatore ha terminato senza produrre l'eseguibile." }
        try { $nextApplication = Start-Process -FilePath $executable -WorkingDirectory $project -WindowStyle Normal -PassThru }
        catch { Write-Host "Avvio anteprima fallito: $($_.Exception.Message)"; Remove-PreviewOutput $executable $directory; continue }
        Stop-PreviewApplication $application
        Remove-PreviewOutput $applicationExecutable $directory
        $application = $nextApplication
        $applicationExecutable = $executable
        Write-Host "Anteprima aggiornata, versione $generation."
    }
} finally {
    if ($null -ne $previousControlC) { [Console]::TreatControlCAsInput = $previousControlC }
    Stop-PreviewApplication $application
    $resolved = [IO.Path]::GetFullPath($directory)
    $boundary = [IO.Path]::GetFullPath((Join-Path $repository 'build')) + [IO.Path]::DirectorySeparatorChar
    if (-not $resolved.StartsWith($boundary, [StringComparison]::OrdinalIgnoreCase)) { throw 'Directory di pulizia esterna a build.' }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
