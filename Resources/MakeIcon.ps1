# Draws the Thunderhead app icon (a thundercloud with a lightning bolt over a dark ridge, in the UI's colours) and writes
#   Resources\Thunderhead.ico  all sizes Windows uses (16-256 px), built into the standalone .exe
#   docs\icon.png              a 256 px preview
#   Source\GUI\AppIcon.h        a 128 px PNG as C++ data, for the editor header and the standalone title bar
# Run from the repository root:  powershell -ExecutionPolicy Bypass -File Resources\MakeIcon.ps1

Add-Type -AssemblyName System.Drawing
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$size = 512   # drawn large, then scaled down for each icon size

function New-Colour ([int] $a, [string] $hex)
{
    $c = [System.Drawing.ColorTranslator]::FromHtml($hex)
    return [System.Drawing.Color]::FromArgb($a, $c.R, $c.G, $c.B)
}

function New-RoundedRect ([float] $x, [float] $y, [float] $w, [float] $h, [float] $r)
{
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90)
    $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure()
    return $p
}

function New-Brush ([int] $a, [string] $hex)
{
    return New-Object System.Drawing.SolidBrush (New-Colour $a $hex)
}

# A round glow, brightest in the middle
function Draw-Glow ($g, [float] $x, [float] $y, [float] $rx, [float] $ry, [int] $alpha, [string] $hex)
{
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $p.AddEllipse(($x - $rx), ($y - $ry), (2 * $rx), (2 * $ry))
    $b = New-Object System.Drawing.Drawing2D.PathGradientBrush ($p)
    $b.CenterColor    = New-Colour $alpha $hex
    $b.SurroundColors = [System.Drawing.Color[]] @((New-Colour 0 $hex))
    $g.FillPath($b, $p)
}

$bitmap = New-Object System.Drawing.Bitmap ($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bitmap)
$g.SmoothingMode     = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
$g.Clear([System.Drawing.Color]::Transparent)

# Rounded tile: night sky, a little lighter towards the horizon
$margin = 16
$tile = New-RoundedRect $margin $margin ($size - 2 * $margin) ($size - 2 * $margin) 96
$sky  = New-Object System.Drawing.Drawing2D.LinearGradientBrush ((New-Object System.Drawing.Rectangle 0, 0, $size, $size),
                                                                   (New-Colour 255 '#0b0d13'), (New-Colour 255 '#2a2438'),
                                                                   [System.Drawing.Drawing2D.LinearGradientMode]::Vertical)
$g.FillPath($sky, $tile)
$g.SetClip($tile)

# Stars
$random = New-Object System.Random 7
for ($i = 0; $i -lt 26; $i++)
{
    $sx = $random.Next($margin, $size - $margin)
    $sy = $random.Next($margin, [int] ($size * 0.35))
    $r  = 1.5 + 2.5 * $random.NextDouble()
    $g.FillEllipse((New-Object System.Drawing.SolidBrush (New-Colour ([int] (90 + 120 * $random.NextDouble())) '#ffffff')),
                    [float] ($sx - $r), [float] ($sy - $r), [float] (2 * $r), [float] (2 * $r))
}

# The flash lights up the sky behind the cloud and the ground below it
Draw-Glow $g 256 300 260 230 80 '#ffb23e'
Draw-Glow $g 225 440 200 70 130 '#ffb23e'

# Thundercloud: overlapping puffs (x, y, radius) on a flat base, lit from the top
$puffs = @((130, 222, 58), (196, 168, 76), (286, 142, 88), (366, 196, 68), (408, 234, 46))
$cloud = New-Object System.Drawing.Drawing2D.GraphicsPath
$cloud.FillMode = [System.Drawing.Drawing2D.FillMode]::Winding
foreach ($p in $puffs) { $cloud.AddEllipse([float] ($p[0] - $p[2]), [float] ($p[1] - $p[2]), [float] (2 * $p[2]), [float] (2 * $p[2])) }
$cloud.AddRectangle((New-Object System.Drawing.RectangleF 130, 200, 278, 80))
$cloudBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush ((New-Object System.Drawing.Rectangle 0, 50, $size, 234),
                                                                          (New-Colour 255 '#a3adc4'), (New-Colour 255 '#363c50'),
                                                                          [System.Drawing.Drawing2D.LinearGradientMode]::Vertical)
$g.FillPath($cloudBrush, $cloud)

# The bolt lights the cloud's belly from inside
$state = $g.Save()
$g.SetClip($cloud, [System.Drawing.Drawing2D.CombineMode]::Intersect)
Draw-Glow $g 272 275 170 95 190 '#ffb23e'
$g.Restore($state)

# Dark ridge along the bottom
$ridge = New-Object System.Drawing.Drawing2D.GraphicsPath
$points = @()
for ($x = 0; $x -le $size; $x += 8)
{
    $y = 430 - 38 * [Math]::Exp(-[Math]::Pow(($x - 150) / 70.0, 2)) - 26 * [Math]::Exp(-[Math]::Pow(($x - 370) / 90.0, 2))
    $points += New-Object System.Drawing.PointF ($x, $y)
}
$points += New-Object System.Drawing.PointF ($size, $size)
$points += New-Object System.Drawing.PointF (0, $size)
$ridge.AddPolygon([System.Drawing.PointF[]] $points)
$g.FillPath((New-Object System.Drawing.SolidBrush (New-Colour 255 '#07080c')), $ridge)

# Lightning bolt: a soft glow, then the bolt itself
$bolt = New-Object System.Drawing.Drawing2D.GraphicsPath
$bolt.AddPolygon([System.Drawing.PointF[]] @((New-Object System.Drawing.PointF 276, 186), (New-Object System.Drawing.PointF 168, 342),
                                              (New-Object System.Drawing.PointF 240, 342), (New-Object System.Drawing.PointF 200, 462),
                                              (New-Object System.Drawing.PointF 346, 294), (New-Object System.Drawing.PointF 272, 294),
                                              (New-Object System.Drawing.PointF 338, 186)))
for ($width = 64; $width -ge 6; $width -= 2)
{
    $pen = New-Object System.Drawing.Pen ((New-Colour 9 '#ffb23e'), $width)
    $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
    $g.DrawPath($pen, $bolt)
}
$boltBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush ((New-Object System.Drawing.Rectangle 0, 180, $size, 290),
                                                                         (New-Colour 255 '#fff0c8'), (New-Colour 255 '#ffb23e'),
                                                                         [System.Drawing.Drawing2D.LinearGradientMode]::Vertical)
$g.FillPath($boltBrush, $bolt)

$g.ResetClip()
$g.DrawPath((New-Object System.Drawing.Pen ((New-Colour 110 '#ffb23e'), 4)), $tile)
$g.Dispose()

# Each icon size, scaled down from the large drawing, as PNG data
function Get-PngBytes ([int] $px)
{
    $small = New-Object System.Drawing.Bitmap ($px, $px, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $sg = [System.Drawing.Graphics]::FromImage($small)
    $sg.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $sg.PixelOffsetMode   = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $sg.DrawImage($bitmap, 0, 0, $px, $px)
    $sg.Dispose()
    $stream = New-Object System.IO.MemoryStream
    $small.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
    $small.Dispose()
    return ,$stream.ToArray()
}

# .ico: a header, one 16-byte entry per size, then the PNG data of each
$sizes  = 16, 20, 24, 32, 40, 48, 64, 128, 256
$images = @($sizes | ForEach-Object { ,(Get-PngBytes $_) })
$file   = New-Object System.IO.MemoryStream
$w      = New-Object System.IO.BinaryWriter ($file)
$w.Write([UInt16] 0); $w.Write([UInt16] 1); $w.Write([UInt16] $sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++)
{
    $px = $sizes[$i] % 256   # 0 means 256
    $w.Write([byte] $px); $w.Write([byte] $px); $w.Write([byte] 0); $w.Write([byte] 0)
    $w.Write([UInt16] 1); $w.Write([UInt16] 32)
    $w.Write([UInt32] $images[$i].Length); $w.Write([UInt32] $offset)
    $offset += $images[$i].Length
}
foreach ($bytes in $images) { $w.Write([byte[]] $bytes) }
$w.Flush()
[System.IO.File]::WriteAllBytes((Join-Path $root 'Resources\Thunderhead.ico'), $file.ToArray())
[System.IO.File]::WriteAllBytes((Join-Path $root 'docs\icon.png'), (Get-PngBytes 256))

# The same picture for the editor, as a C++ byte array (no binary resources in this project)
$png = Get-PngBytes 128
$lines = for ($i = 0; $i -lt $png.Length; $i += 24)
{
    '        ' + (($png[$i..([Math]::Min($i + 23, $png.Length - 1))] | ForEach-Object { '0x{0:x2}' -f $_ }) -join ', ') + ','
}
$header = @(
    '#pragma once'
    ''
    '// The app icon as a 128 px PNG, for the editor header and the standalone window''s title bar.'
    '// Generated by Resources\MakeIcon.ps1: change the drawing there and run it again, don''t edit this file.'
    'namespace AppIcon'
    '{'
    '    inline constexpr unsigned char png[] ='
    '    {'
) + $lines + @(
    '    };'
    '}'
)
[System.IO.File]::WriteAllText((Join-Path $root 'Source\GUI\AppIcon.h'), (($header -join "`r`n") + "`r`n"))

$bitmap.Dispose()

"Wrote Resources\Thunderhead.ico ($($sizes -join ', ') px), docs\icon.png and Source\GUI\AppIcon.h"
