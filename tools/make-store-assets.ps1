# Genereaza iconitele pachetului MSIX (Microsoft Store) din assets/logo.png, in build\msix\Assets (nu se pun in git):
#   Square44x44Logo, Square71x71Logo, Square150x150Logo, Wide310x150Logo, StoreLogo (50x50)
#   Square44x44Logo.targetsize-{16,24,32,48,256}_altform-unplated (bara de activitati, fara placa in spate)
# Rulare: pwsh tools/make-store-assets.ps1 [-Out <dosar>]
param([string]$Out)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot -Parent
if (-not $Out) { $Out = Join-Path $root 'build\msix\Assets' }
New-Item -ItemType Directory -Force $Out | Out-Null
$logo = [System.Drawing.Image]::FromFile((Join-Path $root 'assets\logo.png'))

# w x h: imaginea; s = latura logo-ului, centrat (restul ramane transparent)
function Save([string]$name, [int]$w, [int]$h, [int]$s) {
    $bmp = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'; $g.InterpolationMode = 'HighQualityBicubic'
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.DrawImage($logo, [int](($w - $s) / 2), [int](($h - $s) / 2), $s, $s)
    $g.Dispose()
    $bmp.Save((Join-Path $Out "$name.png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
}

try {
    Save 'Square44x44Logo' 44 44 44
    Save 'Square71x71Logo' 71 71 56
    Save 'Square150x150Logo' 150 150 100
    Save 'Wide310x150Logo' 310 150 100
    Save 'StoreLogo' 50 50 50
    foreach ($t in 16, 24, 32, 48, 256) { Save "Square44x44Logo.targetsize-$($t)_altform-unplated" $t $t $t }
} finally { $logo.Dispose() }
Write-Host "OK: $Out"
