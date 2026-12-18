# Genereaza assets/NimbusMON.ico (16..256 px) si assets/logo.png din aceeasi geometrie
# ca logo-ul desenat in aplicatie (Gfx::logo): "N" alb cu linia de puls turcoaz pe fond bleumarin.
# Rulare: pwsh tools/make-icon.ps1
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot -Parent
$assets = Join-Path $root 'assets'
New-Item -ItemType Directory -Force $assets | Out-Null

$bg = [System.Drawing.Color]::FromArgb(255, 0x05, 0x0E, 0x1E)
$teal = [System.Drawing.Color]::FromArgb(255, 0x19, 0xE6, 0xB5)

function RoundRect([float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure(); return $p
}

function Render([int]$size) {
    $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'
    $g.Clear([System.Drawing.Color]::Transparent)
    $S = [float]$size
    $g.FillPath((New-Object System.Drawing.SolidBrush $bg), (RoundRect 0 0 $S $S ($S * 0.22)))
    # "N"
    # "N" simetric: bare de 22/72 din latura, diagonala de aceeasi grosime perpendiculara (ca Gfx::logo)
    $x = $S * 0.2; $y = $S * 0.2; $s = $S * 0.6; $bw = $s * 22 / 72; $dw = $s * 26.8 / 72
    $white = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::White)
    $g.FillRectangle($white, $x, $y, $bw, $s)
    $g.FillRectangle($white, $x + $s - $bw, $y, $bw, $s)
    $diag = [System.Drawing.PointF[]]@(
        (New-Object System.Drawing.PointF $x, $y), (New-Object System.Drawing.PointF ($x + $dw), $y),
        (New-Object System.Drawing.PointF ($x + $s), ($y + $s)), (New-Object System.Drawing.PointF ($x + $s - $dw), ($y + $s)))
    $g.FillPolygon($white, $diag)
    # linia de puls prin mijloc, simetrica fata de centru, cu o banda de fundal in jur ca sa se distinga de "N"
    $th = [Math]::Max(1.5, $s * 8.5 / 72); $gw = $th + $s * 10 / 72
    $pu = @(@(-0.1667, 0.5), @(0.3194, 0.5), @(0.4167, 0.1806), @(0.5833, 0.8194), @(0.6806, 0.5), @(1.1667, 0.5))
    $pts = [System.Drawing.PointF[]]@($pu | % { New-Object System.Drawing.PointF ($x + $_[0] * $s), ($y + $_[1] * $s) })
    foreach ($spec in @(@($bg, $gw), @($teal, $th))) {
        $pen = New-Object System.Drawing.Pen $spec[0], $spec[1]
        $pen.StartCap = 'Round'; $pen.EndCap = 'Round'; $pen.LineJoin = 'Round'
        $g.DrawLines($pen, $pts); $pen.Dispose()
    }
    $g.Dispose()
    return $bmp
}

# ICO cu intrari PNG (suportat din Windows Vista)
$sizes = 16, 20, 24, 32, 40, 48, 64, 128, 256
$pngs = foreach ($sz in $sizes) {
    $b = Render $sz; $ms = New-Object System.IO.MemoryStream
    $b.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose(); , $ms.ToArray()
}
$out = New-Object System.IO.MemoryStream
$w = New-Object System.IO.BinaryWriter $out
$w.Write([UInt16]0); $w.Write([UInt16]1); $w.Write([UInt16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $sz = $sizes[$i]; $dim = if ($sz -ge 256) { 0 } else { $sz }
    $w.Write([byte]$dim); $w.Write([byte]$dim); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([UInt16]1); $w.Write([UInt16]32); $w.Write([UInt32]$pngs[$i].Length); $w.Write([UInt32]$offset)
    $offset += $pngs[$i].Length
}
foreach ($p in $pngs) { $w.Write($p) }
[IO.File]::WriteAllBytes((Join-Path $assets 'NimbusMON.ico'), $out.ToArray())
$logo = Render 256; $logo.Save((Join-Path $assets 'logo.png'), [System.Drawing.Imaging.ImageFormat]::Png); $logo.Dispose()
Write-Host "OK: assets/NimbusMON.ico, assets/logo.png"
