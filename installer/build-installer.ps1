# Builds todi18n.msi (x64, per user) with the WiX Toolset v7.
#   installer\build-installer.ps1 -BuildDir C:\build\todi18n -VoiceDir C:\data\voice [-Version 0.6.0] [-Output todi18n.msi]
# BuildDir is a CMake build tree (x64, Release) that contains src\port\todi18n.exe and todi18n_ca.dll (targets todi18n, todi18n_ca).
# VoiceDir is the folder whose contents are installed into <install folder>\voice (voice\<language>\... as in the repository's game\voice).
# Needs: dotnet tool install --global wix, wix eula accept wix7, wix extension add -g WixToolset.UI.wixext, wix extension add -g WixToolset.Firewall.wixext
param(
    [Parameter(Mandatory)] [string] $BuildDir,
    [Parameter(Mandatory)] [string] $VoiceDir,
    [string] $Version = '0.6.0',
    [string] $Output = 'todi18n.msi'
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$wix = Join-Path $env:USERPROFILE '.dotnet\tools\wix.exe'
if (-not (Test-Path $wix)) { $wix = 'wix' }
foreach ($p in @($BuildDir, $VoiceDir)) { if (-not (Test-Path $p)) { throw "missing: $p" } }
# WiX resolves a relative path in <Files Include=...> against installer\, not the working directory, and an empty match is no error:
# a relative -VoiceDir once produced an MSI without the voice lines. So both folders become absolute here.
$BuildDir = (Resolve-Path $BuildDir).Path
$VoiceDir = (Resolve-Path $VoiceDir).Path
if (-not (Get-ChildItem $VoiceDir -Recurse -Filter *.wav -File | Select-Object -First 1)) { throw "no .wav files below $VoiceDir" }
$ca = Join-Path $BuildDir 'todi18n_ca.dll'
foreach ($p in @((Join-Path $BuildDir 'src\port\todi18n.exe'), $ca)) { if (-not (Test-Path $p)) { throw "missing: $p" } }

# The license page shows the repository's own license texts: a short notice, LICENSE (MIT) and THIRD_PARTY_NOTICES.txt, as RTF.
function ConvertTo-Rtf([string] $text) {
    $sb = New-Object System.Text.StringBuilder
    foreach ($ch in $text.Replace([string][char]0xFEFF, '').Replace("`r", '').ToCharArray()) {
        $c = [int]$ch
        if ($ch -eq "`n") { [void]$sb.Append("\par`r`n") }
        elseif ($ch -eq '\' -or $ch -eq '{' -or $ch -eq '}') { [void]$sb.Append('\' + $ch) }
        elseif ($c -gt 126 -or ($c -lt 32 -and $ch -ne "`t")) { [void]$sb.Append('\u' + [int16]$c + '?') }
        else { [void]$sb.Append($ch) }
    }
    $sb.ToString()
}
$notice = "todi18n is an independent fan project. The Typing of the Dead and its original game assets belong to Sega. They are not part of this installer: todi18n reads your own, legally obtained US installation and never changes it.`n`nThe original project code of todi18n is available under the MIT license below. Third-party components keep their own licenses and copyright notices, which follow the MIT license. Installing todi18n means you accept these terms.`n`n----------------------------------------`n`n"
$licenseText = $notice + [IO.File]::ReadAllText((Join-Path $repo 'LICENSE'), [Text.Encoding]::UTF8) + "`n----------------------------------------`n`n" + [IO.File]::ReadAllText((Join-Path $repo 'THIRD_PARTY_NOTICES.txt'), [Text.Encoding]::UTF8)
$licenseRtf = Join-Path ([IO.Path]::GetTempPath()) 'todi18n-license.rtf'
[IO.File]::WriteAllText($licenseRtf, "{\rtf1\ansi\ansicpg1252\deff0{\fonttbl{\f0\fmodern Courier New;}}\f0\fs17`r`n" + (ConvertTo-Rtf $licenseText) + "`r`n}", [Text.Encoding]::ASCII)

& $wix build -arch x64 -ext WixToolset.UI.wixext -ext WixToolset.Firewall.wixext `
    -d "LicenseRtf=$licenseRtf" -d "Banner=$(Join-Path $PSScriptRoot 'banner.bmp')" -d "Version=$Version" -d "RepoDir=$repo" -d "BuildDir=$BuildDir" -d "CaDll=$ca" -d "VoiceSource=$VoiceDir" `
    (Join-Path $PSScriptRoot 'todi18n.wxs') (Join-Path $PSScriptRoot 'ui.wxs') -o $Output
if ($LASTEXITCODE -ne 0) { throw "wix build failed ($LASTEXITCODE)" }
Write-Host "wrote $Output"
