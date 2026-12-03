# Builds Rock Band Blitz with NativeXRenderer (this folder, RBBRecomp) and prints the command to run it.
#
# Run from a NEW PowerShell window:
#   powershell -ExecutionPolicy Bypass -File D:\RockBandBlitz_extracted\RBBRecomp\tools\build.ps1
#
# It fetches, into this folder (and Onyx's command line for the launcher's Convert tab, into onyx\ next to it):
#   thirdparty\rexglue-sdk   ElGuslml/rexglue-sdk, branch recomp (the SDK with the changes NativeXRenderer
#                            needs), at $SdkCommit, plus patches\rexglue-sdk-rbb.patch
#   native_x_renderer        ElGuslml/NativeXRenderer at $NxrCommit, plus patches\native-x-renderer-rbb.patch
#   recomp_launcher          ElGuslml/RecompLauncher at $LauncherCommit, plus patches\recomp-launcher-rbb.patch
#                            (Rock Band Blitz Launcher.exe)
# then configures and builds (the SDK is built from source as part of the game; the first build takes a long
# time). Logs go to RBBRecomp\build-logs\. Re-running skips work that is already done.
# The previous build in RBBRex is left as it is.

param(
    [string]$SdkCommit = 'ad3d19415428cd2a7b8d4cf70bba2c47b5ea3901',
    [string]$NxrCommit = '6af3de0779f7c033d62c7b50009d2f0d17c7b415',
    [string]$LauncherCommit = 'da869bffd1924bba4fb9d416c89dd89febc6cf59',
    [switch]$SkipFetch,         # use thirdparty\rexglue-sdk and native_x_renderer as they are
    [switch]$BlitzUltimate,     # also build the Blitz Ultimate mod's patch archive on this PC (Mods tab)
    [switch]$KeepUltimateBranding, # with -BlitzUltimate: keep the mod's startup splash and its main menu logo
    [switch]$Public,            # build the shareable package (package\): no game files or keys in it
    [string]$OnyxVersion = '20261111' # Onyx's command line for the launcher's Convert tab (github.com/mtolly/onyx)
)

$ErrorActionPreference = 'Continue'
$ProjectDir = Split-Path -Parent $PSScriptRoot           # ...\RBBRecomp
$GameRoot   = Split-Path -Parent $ProjectDir             # ...\RockBandBlitz_extracted
$SdkDir     = Join-Path $ProjectDir 'thirdparty\rexglue-sdk'
$NxrDir     = Join-Path $ProjectDir 'native_x_renderer'
$LauncherDir = Join-Path $ProjectDir 'recomp_launcher'
$LogDir     = Join-Path $ProjectDir 'build-logs'
$Clang      = 'C:/Program Files/LLVM/bin/clang.exe'
$ClangXX    = 'C:/Program Files/LLVM/bin/clang++.exe'
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

function Step([string]$Name, [string]$LogName, [scriptblock]$Body) {
    $log = Join-Path $LogDir $LogName
    Write-Host "`n=== $Name ===  (log: $log)" -ForegroundColor Cyan
    "=== $Name  $(Get-Date -Format s)" | Out-File -FilePath $log -Encoding utf8 -Append
    & $Body 2>&1 | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Host
    if ($LASTEXITCODE -ne 0) {
        Write-Host "`n$Name FAILED (exit $LASTEXITCODE). Full log: $log" -ForegroundColor Red
        exit 1
    }
}

# --- Tool checks ---------------------------------------------------------------
foreach ($p in @($Clang, $ClangXX)) {
    if (-not (Test-Path $p)) { Write-Host "Missing $p. Run RBBRex\tools\install-toolchain.ps1 first." -ForegroundColor Red; exit 1 }
}
Write-Host "Clang: $(& $Clang --version | Select-Object -First 1)"
foreach ($t in 'cmake', 'ninja', 'git') {
    if (-not (Get-Command $t -ErrorAction SilentlyContinue)) {
        Write-Host "$t not found on PATH. Open a new terminal after install-toolchain.ps1." -ForegroundColor Red; exit 1
    }
}

# Drives formatted exFAT/FAT32 don't record file ownership, so Git refuses repositories on them ("dubious
# ownership"). Trust this project folder and every repository under it (global config, once): the two checkouts,
# their submodules, and the dependencies CMake downloads into out\build\...\_deps while configuring.
$trusted = @(git config --global --get-all safe.directory 2>$null)
foreach ($dir in @($ProjectDir)) {
    $g = $dir -replace '\\', '/'
    foreach ($entry in @($g, "$g/*")) {
        if ($trusted -notcontains $entry) {
            git config --global --add safe.directory $entry
            Write-Host "Git: trusted $entry (global safe.directory)"
        }
    }
}

# Clones $Url into $Dir (once), checks out $Commit with its submodules, and applies $Patch (once).
function Fetch([string]$Name, [string]$Url, [string]$Dir, [string]$Commit, [string]$Patch, [string]$LogName) {
    if (-not (Test-Path (Join-Path $Dir '.git'))) {
        # LF line endings as in the repository, so the patch applies whatever core.autocrlf says.
        Step "Clone $Name" $LogName { git -c core.longpaths=true -c core.autocrlf=false clone --config core.autocrlf=false $Url $Dir }
    }
    $head = (git -C $Dir rev-parse HEAD 2>$null)
    if (-not $head -or -not $head.StartsWith($Commit)) {
        Step "Check out $Name $($Commit.Substring(0, 7))" $LogName {
            git -C $Dir -c core.longpaths=true fetch origin
            git -C $Dir -c core.longpaths=true reset --hard
            git -C $Dir -c core.longpaths=true checkout --force $Commit
        }
    }
    Step "$Name submodules" $LogName {
        git -C $Dir -c core.longpaths=true submodule update --init --recursive
    }
    if (-not $Patch) { $global:LASTEXITCODE = 0; return }
    git -C $Dir apply --reverse --check --whitespace=nowarn $Patch 2>$null
    if ($LASTEXITCODE -ne 0) {
        # Not applied as it is now: start again from the clean commit (an older version of the patch may be in),
        # then apply it.
        Step "Patch $Name" $LogName {
            git -C $Dir reset --hard --quiet
            git -C $Dir clean -fd --quiet
            git -C $Dir apply --whitespace=nowarn $Patch
        }
    } else {
        Write-Host "$Name : patch already applied"
        $global:LASTEXITCODE = 0
    }
}

# The executables can't be replaced while they run: the link fails with "permission denied".
$running = Get-Process -Name 'Rock Band Blitz Launcher', 'rbb' -ErrorAction SilentlyContinue
if ($running) {
    Write-Host 'Close Rock Band Blitz Launcher and the game first (they are running), then run this script again.' -ForegroundColor Red
    exit 1
}

if (-not $SkipFetch) {
    New-Item -ItemType Directory -Force -Path (Join-Path $ProjectDir 'thirdparty') | Out-Null
    Fetch 'ReXGlue SDK (recomp branch)' 'https://github.com/ElGuslml/rexglue-sdk.git' $SdkDir $SdkCommit `
          (Join-Path $ProjectDir 'patches\rexglue-sdk-rbb.patch') 'fetch-sdk.log'
    Fetch 'NativeXRenderer' 'https://github.com/ElGuslml/NativeXRenderer.git' $NxrDir $NxrCommit `
          (Join-Path $ProjectDir 'patches\native-x-renderer-rbb.patch') 'fetch-nxr.log'
    Fetch 'RecompLauncher' 'https://github.com/ElGuslml/RecompLauncher.git' $LauncherDir $LauncherCommit `
          (Join-Path $ProjectDir 'patches\recomp-launcher-rbb.patch') 'fetch-launcher.log'
}

# --- MSVC environment (headers/libs for Clang, Windows SDK paths) ---------------
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vs = & $vswhere -products * -latest -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { Write-Host 'Visual Studio Build Tools (C++) not found. Run install-toolchain.ps1.' -ForegroundColor Red; exit 1 }
Write-Host "MSVC build tools: $vs"
# NativeXRenderer's DiligentCore needs ATL (atlbase.h), an optional part of the Build Tools.
if (-not (Get-ChildItem -Path (Join-Path $vs 'VC\Tools\MSVC') -Recurse -Filter atlbase.h -ErrorAction SilentlyContinue | Select-Object -First 1)) {
    Write-Host 'ATL is not installed. Run tools\add-atl.ps1 once, then this script again.' -ForegroundColor Red; exit 1
}
Import-Module (Join-Path $vs 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
$env:Path = "C:\Program Files\LLVM\bin;$env:Path"

# --- Configure and build ---------------------------------------------------------
Push-Location $ProjectDir
if ($Public) {
    # The shareable build, in a folder of its own: RBB_PUBLIC=ON (CMakeLists.txt) leaves out this machine's game folder,
    # and the built-in song audio keys.
    $PublicDir = Join-Path $ProjectDir 'out\build\public'
    Step 'Configure (public package)' 'configure-public.log' {
        cmake --preset win-amd64-release -B $PublicDir -DRBB_PUBLIC=ON "-DCMAKE_C_COMPILER=$Clang" "-DCMAKE_CXX_COMPILER=$ClangXX"
    }
    Step 'Build (public package)' 'build-public.log' {
        cmake --build $PublicDir
    }
} else {
    Step 'Configure (SDK + NativeXRenderer + game)' 'configure.log' {
        cmake --preset win-amd64-release "-DCMAKE_C_COMPILER=$Clang" "-DCMAKE_CXX_COMPILER=$ClangXX"
    }
    Step 'Build (SDK, codegen, game, NativeXRenderer; Release)' 'build.log' {
        cmake --build --preset win-amd64-release
    }
}
Pop-Location

# --- Onyx (the launcher's Convert tab) ------------------------------------------------------
# Onyx's command-line build for Windows (github.com/mtolly/onyx, GPL v3, its release $OnyxVersion), in onyx\ next to
# the launcher: it makes Clone Hero songs into Rock Band 3 packages. Downloaded once into out\onyx\, then copied.
function Install-Onyx([string]$Folder) {
    $name = "onyx-command-line-$OnyxVersion-windows-x64"
    $cache = Join-Path $ProjectDir 'out\onyx'
    $zip = Join-Path $cache "$name.zip"
    $dest = Join-Path $Folder 'onyx'
    $stamp = Join-Path $dest 'onyx-version.txt'
    if ((Test-Path $stamp) -and ((Get-Content $stamp -Raw).Trim() -eq $OnyxVersion)) { return }
    New-Item -ItemType Directory -Force -Path $cache | Out-Null
    if (-not (Test-Path $zip)) {
        Write-Host "Onyx: downloading $name.zip"
        $ProgressPreference = 'SilentlyContinue'
        try {
            Invoke-WebRequest -UseBasicParsing -Uri "https://github.com/mtolly/onyx/releases/download/$OnyxVersion/$name.zip" -OutFile "$zip.part"
            Move-Item -Force "$zip.part" $zip
        } catch {
            Write-Host "Onyx: the download failed ($($_.Exception.Message)). The Convert tab says Onyx is missing until it is in $dest." -ForegroundColor Yellow
            Remove-Item -Force "$zip.part" -ErrorAction SilentlyContinue
            return
        }
    }
    $unpacked = Join-Path $cache $name
    if (-not (Test-Path (Join-Path $unpacked 'onyx.exe'))) {
        if (Test-Path $unpacked) { Remove-Item -Recurse -Force $unpacked }
        Expand-Archive -Path $zip -DestinationPath $cache -Force
    }
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    Copy-Item -Recurse $unpacked $dest
    @"
Onyx $OnyxVersion, the command-line build for Windows, by Michael Tolly: https://github.com/mtolly/onyx
Free software under the GNU General Public License v3 (LICENSE.txt). Its source code, this release's:
https://github.com/mtolly/onyx/tree/$OnyxVersion
The launcher's Convert tab runs it (onyx.exe import, onyx.exe build) to make Clone Hero songs into Rock Band 3 packages.
"@ | Set-Content -Path (Join-Path $dest 'ABOUT ONYX.txt') -Encoding ascii
    $OnyxVersion | Set-Content -Path $stamp -Encoding ascii
    Write-Host "Onyx ${OnyxVersion}: in $dest" -ForegroundColor Green
}
Install-Onyx (Join-Path $ProjectDir $(if ($Public) { 'out\build\public' } else { 'out\build\win-amd64-release' }))

# --- The shareable package (-Public) ----------------------------------------------------
# package\RBBRecomp-<version>\ and a .zip of it (the version from res\version.h): the two executables, the runtime DLLs, the licenses and a README.
# Nothing of the game: the player puts their own copy in assets\. Checked below for any game file type.
if ($Public) {
    $PackageRoot = Join-Path $ProjectDir 'package'
    $RecompVersion = '0.0.0'
    $versionLine = Select-String -Path (Join-Path $ProjectDir 'res\version.h') -Pattern 'RECOMP_VERSION_STR\s+"([^"]+)"' | Select-Object -First 1
    if ($versionLine) { $RecompVersion = $versionLine.Matches[0].Groups[1].Value }
    $PackageName = "RBBRecomp-$RecompVersion"
    $PackageDir = Join-Path $PackageRoot $PackageName
    if (Test-Path $PackageDir) { Remove-Item -Recurse -Force $PackageDir }
    New-Item -ItemType Directory -Force -Path (Join-Path $PackageDir 'assets'), (Join-Path $PackageDir 'licenses') | Out-Null
    foreach ($file in @('rbb.exe', 'Rock Band Blitz Launcher.exe', 'rexruntime.dll', 'rexgpu-xenos.dll', 'rexsteam.exe',
                        'nvngx_dlss.dll', 'amd_fidelityfx_vk.dll')) {
        $source = Join-Path $PublicDir $file
        if (Test-Path $source) { Copy-Item $source $PackageDir } else { Write-Host "Package: $file not found in the build" -ForegroundColor Yellow }
    }
    $licenses = Join-Path $PackageDir 'licenses'
    Copy-Item (Join-Path $ProjectDir 'THIRD_PARTY_NOTICES.md') $licenses
    Copy-Item (Join-Path $SdkDir 'LICENSE') (Join-Path $licenses 'rexglue-sdk-LICENSE.txt') -ErrorAction SilentlyContinue
    Copy-Item (Join-Path $NxrDir 'LICENSE') (Join-Path $licenses 'NativeXRenderer-LICENSE.txt') -ErrorAction SilentlyContinue
    Copy-Item (Join-Path $NxrDir 'THIRD_PARTY_NOTICES.md') (Join-Path $licenses 'NativeXRenderer-THIRD_PARTY_NOTICES.md') -ErrorAction SilentlyContinue
    foreach ($name in @('ffx_api', 'cas', 'diligent-core', 'smaa', 'fsr1', 'nis', 'xegtao')) {
        $found = Get-ChildItem -Path (Join-Path $NxrDir "thirdparty\$name") -Filter 'Licen*' -File -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { Copy-Item $found.FullName (Join-Path $licenses "$name-$($found.Name)") }
    }
    Copy-Item (Join-Path $LauncherDir 'LICENSE') (Join-Path $licenses 'RecompLauncher-LICENSE.txt') -ErrorAction SilentlyContinue
    Copy-Item (Join-Path $LauncherDir 'fonts\OFL-*.txt') $licenses -ErrorAction SilentlyContinue
    # The button glyphs (the project's glyphs\ folder, copied next to rbb.exe by the build): the launcher's and the game's.
    $glyphs = Join-Path $PublicDir 'glyphs'
    if (Test-Path $glyphs) {
        Copy-Item -Recurse $glyphs (Join-Path $PackageDir 'glyphs')
    } else {
        Write-Host 'Package: glyphs\ not found in the build; the launcher draws its own glyphs.' -ForegroundColor Yellow
    }
    # The Recompiled logo's plate (the project's logo\ folder, copied next to rbb.exe by the build).
    $logo = Join-Path $PublicDir 'logo'
    if (Test-Path $logo) { Copy-Item -Recurse $logo (Join-Path $PackageDir 'logo') }
    # Onyx (the Convert tab), a program of its own with its license and where its source is.
    $onyx = Join-Path $PublicDir 'onyx'
    if (Test-Path (Join-Path $onyx 'onyx.exe')) {
        Copy-Item -Recurse $onyx (Join-Path $PackageDir 'onyx')
        Copy-Item (Join-Path $onyx 'LICENSE.txt') (Join-Path $licenses 'Onyx-LICENSE.txt') -ErrorAction SilentlyContinue
    } else {
        Write-Host 'Package: Onyx not found in the build; the Convert tab will say it is missing.' -ForegroundColor Yellow
    }
    @"
The launcher installs your own copy of Rock Band Blitz here from its Xbox Live Arcade package. Or put the
package's contents here yourself, with default.xex and the gen folder directly in this folder.
The game is not included.
"@ | Set-Content -Path (Join-Path $PackageDir 'assets\PUT YOUR GAME FILES HERE.txt') -Encoding ascii
    @"
RBBRecomp $RecompVersion - Rock Band Blitz (Xbox 360) running natively on Windows, drawn with Vulkan.

THE GAME IS NOT INCLUDED. You need your own copy of Rock Band Blitz for Xbox 360.

Setup
1. Open "Rock Band Blitz Launcher.exe" and choose your own Rock Band Blitz Xbox Live Arcade package (the game's
   LIVE/PIRS file, usually named with 40 hex digits; pick "Xbox Live Arcade package" in the file dialog). The
   launcher checks it is this game and installs it into the assets folder. (Or copy an already extracted copy
   there yourself, so that assets\default.xex and assets\gen\ exist.)
2. Optional, for encrypted song audio: a mogg_keys.txt of your own next to rbb.exe (one line per encryption
   method: the key as stored in default.xex, then its real key, each as 32 hex digits). Not included.
3. In the launcher: graphics, frame rate, ultrawide, controls and your DLC folder.
   Press Play.
4. Optional: the Convert tab makes Clone Hero songs (song folders, .sng files) into Rock Band 3 packages, in
   the "RB3-Blitz Conversions" folder of your DLC folder. It uses Onyx (onyx\, github.com/mtolly/onyx, GPL v3).

Requirements: Windows 10 or 11 (64-bit), a Vulkan 1.3 graphics card, a CPU with SSE4.2.

Settings and saves are kept in userdata\ next to rbb.exe. Licenses of the included components are in licenses\.
Rock Band Blitz is a trademark of its owners; this project is not affiliated with or endorsed by them.
"@ | Set-Content -Path (Join-Path $PackageDir 'README.txt') -Encoding ascii
    # Nothing of the game: no archive, header, executable image, song or picture of it.
    # (Onyx's own folder aside: its pictures and files are its program's, not the game's; and the glyphs' folder: the
    # controllers' button pictures, CC0, none of the game's.)
    $onyxDir = Join-Path $PackageDir 'onyx'
    $glyphsDir = Join-Path $PackageDir 'glyphs'
    # and the logo's plate (logo\recompiled_plate.png, the project's own art).
    $logoPlate = Join-Path $PackageDir 'logo\recompiled_plate.png'
    $gameFiles = Get-ChildItem -Path $PackageDir -Recurse -File |
        Where-Object { -not $_.FullName.StartsWith($onyxDir + [IO.Path]::DirectorySeparatorChar) } |
        Where-Object { -not $_.FullName.StartsWith($glyphsDir + [IO.Path]::DirectorySeparatorChar) } |
        Where-Object { $_.FullName -ne $logoPlate } |
        Where-Object { $_.Extension -in @('.ark', '.hdr', '.xex', '.mogg', '.milo', '.png', '.dta', '.dtb', '.ico', '.map', '.dmp') -or $_.Name -eq 'mogg_keys.txt' }
    if ($gameFiles) {
        Write-Host 'Package: files that must not be shared were found; nothing zipped:' -ForegroundColor Red
        $gameFiles | ForEach-Object { Write-Host "  $($_.FullName)" }
        exit 1
    }
    $zip = Join-Path $PackageRoot "$PackageName.zip"
    if (Test-Path $zip) { Remove-Item -Force $zip }
    Compress-Archive -Path $PackageDir -DestinationPath $zip
    Write-Host "`nPackage: $PackageDir" -ForegroundColor Green
    Write-Host "Zip:     $zip" -ForegroundColor Green
    exit 0
}

# --- Blitz Ultimate (optional, -BlitzUltimate) --------------------------------------
# The mod's scripts (github.com/ultimate-mods-rb/blitz-ultimate), built on this PC with its own tools (Python and its
# arkhelper.exe) into a patch archive, copied to mods\blitz_ultimate\gen next to rbb.exe. The launcher's Mods tab
# turns it on (rbb_blitz_ultimate). Its files are the mod authors' and stay out of this project.
if ($BlitzUltimate) {
    $BuSrc = Join-Path $ProjectDir 'mods-src\blitz-ultimate'
    $python = (Get-Command py -ErrorAction SilentlyContinue)
    if (-not $python) { $python = (Get-Command python -ErrorAction SilentlyContinue) }
    if (-not $python) {
        Write-Host 'Blitz Ultimate: Python is not installed (python.org). Install it, then run this script again with -BlitzUltimate.' -ForegroundColor Red
    } else {
        if (-not (Test-Path (Join-Path $BuSrc '.git'))) {
            Step 'Clone Blitz Ultimate' 'fetch-blitz-ultimate.log' {
                git -c core.longpaths=true clone --recurse-submodules https://github.com/ultimate-mods-rb/blitz-ultimate.git $BuSrc
            }
        } else {
            Step 'Update Blitz Ultimate' 'fetch-blitz-ultimate.log' {
                git -C $BuSrc checkout -- _ark/ui/startup/startup.dta _ark/ui/splash/splash.dta
                git -C $BuSrc pull --ff-only
                git -C $BuSrc submodule update --init --recursive
            }
        }
        # This PC's copy only: without the mod's "Ultimate Mods" splash at startup (its entry in startup.dta's
        # splash_order) and with the game's own main menu logo (splash.dta's two set_bitmap lines that put the mod's
        # pictures on the menu's textures). -KeepUltimateBranding leaves them.
        if (-not $KeepUltimateBranding) {
            $startup = Join-Path $BuSrc '_ark\ui\startup\startup.dta'
            $splash = Join-Path $BuSrc '_ark\ui\splash\splash.dta'
            $lines = Get-Content $startup | Where-Object { $_ -notmatch 'ulti/ultimate_mods\.milo' }
            Set-Content -Path $startup -Value $lines -Encoding ascii
            $lines = Get-Content $splash | Where-Object { $_ -notmatch 'set_bitmap\s+"ulti/(splash_static|logo_anim)\.png"' }
            Set-Content -Path $splash -Value $lines -Encoding ascii
            Write-Host 'Blitz Ultimate: built without its startup splash and with the game''s own main menu logo.'
        }
        Push-Location $BuSrc
        Step 'Build Blitz Ultimate (patch archive)' 'blitz-ultimate.log' { & $python.Source _build_xbox.py }
        Pop-Location
        $BuGen = Join-Path $BuSrc '_build\xbox\gen'
        # Installed as a mod pack (the launcher's Mods > Packs), switched on there: Mods\blitz-ultimate\files\gen and
        # a mod.toml, as the launcher's Add mod makes from the mod's build.
        $BuPack = Join-Path $ProjectDir 'out\build\win-amd64-release\userdata\Mods\blitz-ultimate'
        $BuDest = Join-Path $BuPack 'files\gen'
        if (Test-Path (Join-Path $BuGen 'patch_xbox.hdr')) {
            if (Test-Path $BuDest) { Remove-Item -Recurse -Force $BuDest }
            New-Item -ItemType Directory -Force -Path $BuDest | Out-Null
            Copy-Item -Path (Join-Path $BuGen '*') -Destination $BuDest -Recurse -Force
            @"
format = 1
id = "blitz-ultimate"
name = "Blitz Ultimate"
title_id = "5841122D"
description = "Loaded by the game over its own files (its update: device)."
"@ | Set-Content -Path (Join-Path $BuPack 'mod.toml') -Encoding ascii
            Write-Host "Blitz Ultimate: installed as a mod pack in $BuPack. Switch it on in the launcher: Mods > Packs." -ForegroundColor Green
        } else {
            Write-Host 'Blitz Ultimate: the build made no gen\patch_xbox.hdr; see build-logs\blitz-ultimate.log.' -ForegroundColor Yellow
        }
    }
}

$exe = Get-ChildItem -Path (Join-Path $ProjectDir 'out\build\win-amd64-release') -Recurse -Filter rbb.exe -ErrorAction SilentlyContinue |
       Select-Object -First 1
if ($exe) {
    Write-Host "`nBuilt: $($exe.FullName)" -ForegroundColor Green
    Write-Host "Run it from its folder:" -ForegroundColor Green
    Write-Host "  cd '$($exe.DirectoryName)'"
    Write-Host "  .\rbb.exe"
    $launcher = Join-Path $exe.DirectoryName 'Rock Band Blitz Launcher.exe'
    if (Test-Path $launcher) {
        Write-Host "Or open the launcher (graphics settings, frame rate, ultrawide, DLC):" -ForegroundColor Green
        Write-Host "  & '$launcher'"
    }
} else {
    Write-Host 'Build finished but rbb.exe was not found; check build-logs\build.log.' -ForegroundColor Yellow
}
