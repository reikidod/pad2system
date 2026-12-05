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
$graphics.DrawPath((New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(180, 111, 181, 255), 3)), $tile)

# Controller shell: one continuous rounded body with two ergonomic grips.
$body = New-Object System.Drawing.Drawing2D.GraphicsPath
$body.AddEllipse(31, 126, 91, 106)
$body.AddEllipse(134, 126, 91, 106)
$body.AddPath((New-RoundedPath 55 84 146 112 42), $false)
$bodyBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 226, 239, 255))
$graphics.FillPath($bodyBrush, $body)
$graphics.DrawPath((New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(145, 255, 255, 255), 2)), $body)

# D-pad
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
    $graphics.FillEllipse($fill, $button.X - 10, $button.Y - 10, 20, 20)
    $graphics.DrawEllipse($pen, $button.X - 10, $button.Y - 10, 20, 20)
    $graphics.FillEllipse((New-Object System.Drawing.SolidBrush($button.C)), $button.X - 3, $button.Y - 3, 6, 6)
}
$graphics.FillPath((New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(255, 74, 157, 255))), (New-RoundedPath 116 101 30 7 3))

$stream = New-Object System.IO.MemoryStream
$bitmap.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
$png = $stream.ToArray()
$directory = Split-Path -Parent $OutputPath
New-Item -ItemType Directory -Force $directory | Out-Null
$file = [System.IO.File]::Open($OutputPath, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write)
$writer = New-Object System.IO.BinaryWriter($file)
try {
    $writer.Write([UInt16]0)       # reserved
    $writer.Write([UInt16]1)       # ICO
    $writer.Write([UInt16]1)       # image count
    $writer.Write([Byte]0)         # 256px width is encoded as 0
    $writer.Write([Byte]0)         # 256px height is encoded as 0
    $writer.Write([Byte]0)         # palette
    $writer.Write([Byte]0)         # reserved
    $writer.Write([UInt16]1)       # planes
    $writer.Write([UInt16]32)      # bits per pixel
    $writer.Write([UInt32]$png.Length)
    $writer.Write([UInt32]22)      # image offset
    $writer.Write($png)
}
finally {
    $writer.Dispose()
    $file.Dispose()
    $stream.Dispose()
    $graphics.Dispose()
    $bitmap.Dispose()
    $tile.Dispose()
    $tileBrush.Dispose()
    $body.Dispose()
    $bodyBrush.Dispose()
    $dark.Dispose()
    $blue.Dispose()
}
Write-Host "Generated Pad2System icon: $OutputPath"
