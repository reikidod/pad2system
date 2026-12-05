param(
    [Parameter(Mandatory = $true)]
    [string]$OutputPath
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$size = 256
$bitmap = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$graphics = [System.Drawing.Graphics]::FromImage($bitmap)
$graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$graphics.Clear([System.Drawing.Color]::Transparent)

function New-RoundedPath([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r * 2
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    return $path
}

$tile = New-RoundedPath 8 8 240 240 54
$tileBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush(
    (New-Object System.Drawing.Point(0, 0)),
    (New-Object System.Drawing.Point(0, 256)),
    ([System.Drawing.Color]::FromArgb(255, 40, 91, 150)),
    ([System.Drawing.Color]::FromArgb(255, 18, 33, 57))
)
$graphics.FillPath($tileBrush, $tile)
$tilePen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(180, 111, 181, 255), 3)
$graphics.DrawPath($tilePen, $tile)

# Controller silhouette.
$body = New-Object System.Drawing.Drawing2D.GraphicsPath
$body.AddEllipse(31, 126, 91, 106)
$body.AddEllipse(134, 126, 91, 106)
$body.AddPath((New-RoundedPath 55 84 146 112 42), $false)
$bodyBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 226, 239, 255))
$bodyPen = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(145, 255, 255, 255), 2)
$graphics.FillPath($bodyBrush, $body)
$graphics.DrawPath($bodyPen, $body)

# D-pad.
$dark = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 43, 74, 112))
$blue = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 104, 170, 241))
$graphics.FillPath($dark, (New-RoundedPath 77 116 20 57 6))
$graphics.FillPath($dark, (New-RoundedPath 59 134 56 20 6))
$graphics.FillPath($blue, (New-RoundedPath 82 120 10 49 4))
$graphics.FillPath($blue, (New-RoundedPath 63 139 48 10 4))

# Four distinct action buttons.
$buttons = @(
    @{ X = 169; Y = 113; C = [System.Drawing.Color]::FromArgb(255, 72, 190, 255) },
    @{ X = 188; Y = 132; C = [System.Drawing.Color]::FromArgb(255, 92, 218, 165) },
    @{ X = 150; Y = 132; C = [System.Drawing.Color]::FromArgb(255, 194, 128, 255) },
    @{ X = 169; Y = 151; C = [System.Drawing.Color]::FromArgb(255, 255, 112, 130) }
)
foreach ($button in $buttons) {
    $fill = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 37, 65, 101))
    $pen = New-Object System.Drawing.Pen($button.C, 4)
    $center = New-Object System.Drawing.SolidBrush($button.C)
    $graphics.FillEllipse($fill, $button.X - 10, $button.Y - 10, 20, 20)
    $graphics.DrawEllipse($pen, $button.X - 10, $button.Y - 10, 20, 20)
    $graphics.FillEllipse($center, $button.X - 3, $button.Y - 3, 6, 6)
    $fill.Dispose()
    $pen.Dispose()
    $center.Dispose()
}
$touchBar = New-RoundedPath 116 101 30 7 3
$graphics.FillPath((New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 74, 157, 255))), $touchBar)

# Windows shell icons need several sizes: small taskbar/list icons and large
# Explorer/shortcut icons. Each ICO entry is a PNG payload for Vista+ Windows.
$sizes = @(16, 24, 32, 48, 64, 128, 256)
$images = @()
foreach ($iconSize in $sizes) {
    $scaled = New-Object System.Drawing.Bitmap($iconSize, $iconSize, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $scaledGraphics = [System.Drawing.Graphics]::FromImage($scaled)
    $scaledGraphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $scaledGraphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality
    $scaledGraphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $scaledGraphics.DrawImage($bitmap, 0, 0, $iconSize, $iconSize)
    $stream = New-Object System.IO.MemoryStream
    $scaled.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
    $images += ,@{ Size = $iconSize; Bytes = $stream.ToArray() }
    $stream.Dispose()
    $scaledGraphics.Dispose()
    $scaled.Dispose()
}

$directory = Split-Path -Parent $OutputPath
New-Item -ItemType Directory -Force $directory | Out-Null
$file = [System.IO.File]::Open($OutputPath, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write)
$writer = New-Object System.IO.BinaryWriter($file)
try {
    $writer.Write([UInt16]0)
    $writer.Write([UInt16]1)
    $writer.Write([UInt16]$images.Count)

    $offset = 6 + (16 * $images.Count)
    foreach ($entry in $images) {
        $dimension = if ($entry.Size -eq 256) { 0 } else { [byte]$entry.Size }
        $writer.Write([byte]$dimension)
        $writer.Write([byte]$dimension)
        $writer.Write([byte]0)
        $writer.Write([byte]0)
        $writer.Write([UInt16]1)
        $writer.Write([UInt16]32)
        $writer.Write([UInt32]$entry.Bytes.Length)
        $writer.Write([UInt32]$offset)
        $offset += $entry.Bytes.Length
    }
    foreach ($entry in $images) {
        $writer.Write($entry.Bytes)
    }
}
finally {
    $writer.Dispose()
    $file.Dispose()
    $graphics.Dispose()
    $bitmap.Dispose()
    $tile.Dispose()
    $tileBrush.Dispose()
    $tilePen.Dispose()
    $body.Dispose()
    $bodyBrush.Dispose()
    $bodyPen.Dispose()
    $dark.Dispose()
    $blue.Dispose()
    $touchBar.Dispose()
}
Write-Host "Generated multi-size Pad2System icon ($($sizes -join ', ') px): $OutputPath"
