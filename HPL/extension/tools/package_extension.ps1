$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
$extensionDirectory = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$manifest = Get-Content (Join-Path $extensionDirectory 'package.json') -Raw | ConvertFrom-Json
$PACKAGE_FILES = @(
    'package.json',
    'README.md',
    'language_configuration.json',
    'hpls_configuration.json',
    'syntaxes/hpl_language.json',
    'syntaxes/hpls_language.json',
    'snippets/hpl.json',
    'snippets/hpls.json',
    'src/extension.js',
    'src/preview.js',
    'src/preview/session.js',
    'src/preview/processes.js',
    'src/preview_paths.js',
    'src/colors.js',
    'src/components.js',
    'src/completion_catalog.js',
    'src/completions/general.js',
    'src/completions/source_index.js',
    'src/diagnostics/controller.js',
    'src/diagnostics/parsing.js',
    'src/diagnostics/entry.js',
    'src/diagnostics/runner.js',
    'src/diagnostics/snapshot.js',
    'themes/hpl_midnight.json',
    'icons/hpl.png',
    'icons/hpls.png',
    'examples/editor_preview.hpl'
)
$PACKAGE_TIMESTAMP = [DateTimeOffset]::new(1980, 1, 1, 0, 0, 0, [TimeSpan]::Zero)

# ====== write_archive_text ====== #
function write_archive_text($archive, $name, $text) {
    $entry = $archive.CreateEntry($name, [System.IO.Compression.CompressionLevel]::Optimal)
    $entry.LastWriteTime = $PACKAGE_TIMESTAMP
    $stream = $entry.Open()
    $writer = [System.IO.StreamWriter]::new($stream, [System.Text.UTF8Encoding]::new($false))
    try { $writer.Write($text) } finally { $writer.Dispose(); $stream.Dispose() }
}

# ====== write_archive_file ====== #
function write_archive_file($archive, $relativePath) {
    $entry = $archive.CreateEntry("extension/$relativePath", [System.IO.Compression.CompressionLevel]::Optimal)
    $entry.LastWriteTime = $PACKAGE_TIMESTAMP
    $source = [System.IO.File]::OpenRead((Join-Path $extensionDirectory $relativePath))
    $destination = $entry.Open()
    try { $source.CopyTo($destination) } finally { $source.Dispose(); $destination.Dispose() }
}

# ====== build_package_manifest ====== #
function build_package_manifest {
    $template = Get-Content (Join-Path $PSScriptRoot 'package_manifest.xml') -Raw
    $fields = @{
        NAME = $manifest.name; VERSION = $manifest.version; PUBLISHER = $manifest.publisher
        DISPLAY_NAME = $manifest.displayName; DESCRIPTION = $manifest.description
        ENGINE = $manifest.engines.vscode
    }
    foreach ($field in $fields.Keys) {
        $template = $template.Replace("{{$field}}", [System.Security.SecurityElement]::Escape($fields[$field]))
    }
    return $template
}

$outputDirectory = Join-Path $extensionDirectory 'dist'
[System.IO.Directory]::CreateDirectory($outputDirectory) | Out-Null
$packagePath = Join-Path $outputDirectory "$($manifest.name)-$($manifest.version).vsix"
$stream = [System.IO.File]::Create($packagePath)
$archive = [System.IO.Compression.ZipArchive]::new($stream, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    write_archive_text $archive 'extension.vsixmanifest' (build_package_manifest)
    write_archive_text $archive '[Content_Types].xml' (Get-Content (Join-Path $PSScriptRoot 'content_types.xml') -Raw)
    foreach ($relativePath in $PACKAGE_FILES) { write_archive_file $archive $relativePath }
} finally {
    $archive.Dispose()
    $stream.Dispose()
}
Write-Output $packagePath
