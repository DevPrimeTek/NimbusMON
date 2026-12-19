# Construieste pachetele de release in dist/:
#   NimbusMON-Setup-<versiune>.exe        instalatorul (contine aplicatia)
#   NimbusMON-<versiune>-portable.zip     doar exe-ul + licenta, fara instalare
#   SHA256SUMS.txt                        sumele de control
# Rulare: pwsh tools/release.ps1
#
# Cu -Store: varianta Microsoft Store (build.bat store), impachetata ca dist/NimbusMON-<versiune>.msix si adaugata in
# SHA256SUMS.txt. Nesemnata: Store-ul semneaza pachetul. Identitatea vine din store/identity.json (goala = identitate de test).
# Nu sterge ce a facut rularea normala in dist/. Rulare: pwsh tools/release.ps1 -Store
param([switch]$Store)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Push-Location $root
try {
    $vh = Get-Content src/version.h -Raw
    $ver = '{0}.{1}.{2}' -f ([regex]::Match($vh, 'NM_VER_MAJOR (\d+)').Groups[1].Value),
        ([regex]::Match($vh, 'NM_VER_MINOR (\d+)').Groups[1].Value), ([regex]::Match($vh, 'NM_VER_PATCH (\d+)').Groups[1].Value)
    if ($Store) {
        Remove-Item build/store, build/obj/store, build/msix -Recurse -Force -ErrorAction SilentlyContinue
        & cmd.exe /c "`"$root\build.bat`" store"
        if ($LASTEXITCODE) { throw "build.bat store a esuat ($LASTEXITCODE)" }
        $msix = 'build/msix'
        New-Item -ItemType Directory $msix | Out-Null
        Copy-Item build/store/NimbusMON.exe, LICENSE.md $msix
        & "$PSScriptRoot/make-store-assets.ps1" -Out (Join-Path $root 'build/msix/Assets')
        # identitatea din Partner Center (Product identity); goala = identitate de test, ca pachetul sa se poata face oricand
        $id = Get-Content store/identity.json -Raw | ConvertFrom-Json
        $name = if ($id.identityName) { $id.identityName } else { 'DevPrimeTek.NimbusMON' }
        $pub = if ($id.publisher) { $id.publisher } else { 'CN=DevPrimeTek-Test' }
        $pubName = if ($id.publisherDisplayName) { $id.publisherDisplayName } else { 'DevPrimeTek' }
        $esc = { param($v) [System.Security.SecurityElement]::Escape([string]$v) }
        $xml = (Get-Content store/AppxManifest.xml -Raw).Replace('{{IDENTITY_NAME}}', (& $esc $name))
        $xml = $xml.Replace('{{PUBLISHER}}', (& $esc $pub)).Replace('{{PUBLISHER_DISPLAY}}', (& $esc $pubName)).Replace('{{VERSION}}', "$ver.0")
        $dir = Join-Path $root 'build\msix'
        [System.IO.File]::WriteAllText((Join-Path $dir 'AppxManifest.xml'), $xml, (New-Object System.Text.UTF8Encoding $false))
        # makeappx / makepri din cel mai nou Windows SDK instalat
        $kits = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
        $sdk = Get-ChildItem $kits -Directory | Where-Object { $_.Name -match '^10\.' -and (Test-Path (Join-Path $_.FullName 'x64\makeappx.exe')) } |
            Sort-Object { [version]$_.Name } | Select-Object -Last 1
        if (-not $sdk) { throw "Nu am gasit makeappx.exe (Windows SDK) in $kits" }
        $tools = Join-Path $sdk.FullName 'x64'
        # resources.pri: ca Windows sa gaseasca variantele iconitei (targetsize, altform-unplated)
        $cfg = Join-Path $root 'build\priconfig.xml'
        & (Join-Path $tools 'makepri.exe') createconfig /cf $cfg /dq en-US /pv 10.0.0 /o
        if ($LASTEXITCODE) { throw "makepri createconfig a esuat ($LASTEXITCODE)" }
        & (Join-Path $tools 'makepri.exe') new /pr $dir /cf $cfg /mn (Join-Path $dir 'AppxManifest.xml') /of (Join-Path $dir 'resources.pri') /o
        if ($LASTEXITCODE) { throw "makepri new a esuat ($LASTEXITCODE)" }
        New-Item -ItemType Directory -Force dist | Out-Null
        $pkg = "dist/NimbusMON-$ver.msix"
        & (Join-Path $tools 'makeappx.exe') pack /o /d $dir /p (Join-Path $root "dist\NimbusMON-$ver.msix")
        if ($LASTEXITCODE) { throw "makeappx pack a esuat ($LASTEXITCODE)" }
        # sumele de control: toate fisierele din dist/ (si cele facute de rularea normala)
        Get-ChildItem dist -File | Where-Object Name -ne 'SHA256SUMS.txt' |
            ForEach-Object { '{0}  {1}' -f (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLower(), $_.Name } |
            Set-Content dist/SHA256SUMS.txt -Encoding ascii
        Get-ChildItem dist | Format-Table Name, Length -AutoSize
        Write-Host "OK: $pkg (nesemnat; il semneaza Microsoft Store)"
        return
    }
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
