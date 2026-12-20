param(
    [Parameter(Mandatory = $true)][string]$SourcePath,
    [Parameter(Mandatory = $true)][string]$IconPath
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$ICON_SIZES = @(16, 24, 32, 48, 64, 128, 256)
$ICON_HEADER_BYTES = 6
$ICON_ENTRY_BYTES = 16

# ====== render_icon_frame ====== #
function render_icon_frame($sourceImage, $size) {
    $bitmap = [System.Drawing.Bitmap]::new($size, $size)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $stream = [System.IO.MemoryStream]::new()
    try {
        $graphics.Clear([System.Drawing.Color]::Transparent)
        $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $graphics.DrawImage($sourceImage, 0, 0, $size, $size)
        $bitmap.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
        return ,$stream.ToArray()
    } finally {
        $stream.Dispose()
        $graphics.Dispose()
        $bitmap.Dispose()
    }
}

# ====== write_icon_entry ====== #
function write_icon_entry($writer, $frame, $offset) {
    $dimension = if ($frame.Size -eq 256) { 0 } else { $frame.Size }
    $writer.Write([byte]$dimension)
    $writer.Write([byte]$dimension)
    $writer.Write([byte]0)
    $writer.Write([byte]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]32)
    $writer.Write([uint32]$frame.Bytes.Length)
    $writer.Write([uint32]$offset)
}

# ====== write_icon_file ====== #
function write_icon_file($frames, $path) {
    $stream = [System.IO.File]::Create($path)
    $writer = [System.IO.BinaryWriter]::new($stream)
    try {
        $writer.Write([uint16]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]$frames.Count)
        $offset = $ICON_HEADER_BYTES + $ICON_ENTRY_BYTES * $frames.Count
        foreach ($frame in $frames) {
            write_icon_entry $writer $frame $offset
            $offset += $frame.Bytes.Length
        }
        foreach ($frame in $frames) {
            $writer.Write([byte[]]$frame.Bytes)
        }
    } finally {
        $writer.Dispose()
        $stream.Dispose()
    }
}

$sourceImage = [System.Drawing.Image]::FromFile([System.IO.Path]::GetFullPath($SourcePath))
try {
    if ($sourceImage.Width -ne $sourceImage.Height) {
        throw 'The source icon must be square.'
    }
    $frames = @($ICON_SIZES | ForEach-Object {
        [pscustomobject]@{ Size = $_; Bytes = render_icon_frame $sourceImage $_ }
    })
    write_icon_file $frames ([System.IO.Path]::GetFullPath($IconPath))
} finally {
    $sourceImage.Dispose()
}
