# Adds ATL (the "C++ ATL for latest build tools" component) to the installed Visual Studio Build Tools.
# NativeXRenderer's DiligentCore includes atlbase.h. Run once; it asks for administrator rights:
#   powershell -ExecutionPolicy Bypass -File D:\RockBandBlitz_extracted\RBBRecomp\tools\add-atl.ps1

$installer = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\setup.exe"
$vswhere   = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -products * -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { Write-Host 'Visual Studio Build Tools (C++) not found.' -ForegroundColor Red; exit 1 }
Write-Host "Adding ATL to $vs (a Visual Studio Installer window shows the progress)..."
$p = Start-Process -FilePath $installer -Verb RunAs -Wait -PassThru -ArgumentList @(
    'modify', '--installPath', "`"$vs`"",
    '--add', 'Microsoft.VisualStudio.Component.VC.ATL',
    '--passive', '--norestart')
$atl = Get-ChildItem -Path (Join-Path $vs 'VC\Tools\MSVC') -Recurse -Filter atlbase.h -ErrorAction SilentlyContinue | Select-Object -First 1
if ($atl) {
    Write-Host "ATL installed: $($atl.FullName)" -ForegroundColor Green
} else {
    Write-Host "ATL not found after the installer (exit code $($p.ExitCode)). Open Visual Studio Installer, Modify the Build Tools, and tick 'C++ ATL for latest build tools'." -ForegroundColor Red
    exit 1
}
