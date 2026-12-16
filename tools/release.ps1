# Construieste pachetele de release in dist/:
#   NimbusMON-Setup-<versiune>.exe        instalatorul (contine aplicatia)
#   NimbusMON-<versiune>-portable.zip     doar exe-ul + licenta, fara instalare
#   SHA256SUMS.txt                        sumele de control
# Rulare: pwsh tools/release.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Push-Location $root
try {
    $vh = Get-Content src/version.h -Raw
    $ver = '{0}.{1}.{2}' -f ([regex]::Match($vh, 'NM_VER_MAJOR (\d+)').Groups[1].Value),
        ([regex]::Match($vh, 'NM_VER_MINOR (\d+)').Groups[1].Value), ([regex]::Match($vh, 'NM_VER_PATCH (\d+)').Groups[1].Value)
    Remove-Item build -Recurse -Force -ErrorAction SilentlyContinue
    & cmd.exe /c "`"$root\build.bat`" setup"
    if ($LASTEXITCODE) { throw "build.bat a esuat ($LASTEXITCODE)" }
    Remove-Item dist -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory dist | Out-Null
    Copy-Item build/NimbusMON-Setup.exe "dist/NimbusMON-Setup-$ver.exe"
    $pkg = New-Item -ItemType Directory "build/portable/NimbusMON"
    Copy-Item build/NimbusMON.exe, LICENSE.md, README.md $pkg
    Compress-Archive -Path "$pkg/*" -DestinationPath "dist/NimbusMON-$ver-portable.zip" -CompressionLevel Optimal
    Get-ChildItem dist -File | ForEach-Object { '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name } |
        Set-Content dist/SHA256SUMS.txt -Encoding ascii
    Get-ChildItem dist | Format-Table Name, Length -AutoSize
    Write-Host "OK: dist/ (versiunea $ver)"
} finally { Pop-Location }
