$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

$repoRoot = Split-Path -Parent $PSScriptRoot
$fw = Join-Path $repoRoot 'tlsr8359\firmware'

# Telink SDK sources and the complete matching Newlib sysroot are excluded
# from the public repository. Supply an authorized local SDK snapshot via
# BOWTZ_TELINK_SDK_ROOT (root containing components/ and tc32_windows/), or
# retain the ignored local _ref/Firmware snapshot used by this workstation.
$externalSdkCandidates = @()
if ($env:BOWTZ_TELINK_SDK_ROOT) {
    $externalRoot = (Resolve-Path -LiteralPath $env:BOWTZ_TELINK_SDK_ROOT).Path
    $externalSdkCandidates += $externalRoot
    $externalSdkCandidates += (Join-Path $externalRoot 'Firmware')
}
$externalSdkCandidates += (Join-Path $repoRoot '_ref\Firmware')
$newlibIncludeSource = $null
$sourceComponents = $null
foreach ($candidate in $externalSdkCandidates) {
    if (-not $sourceComponents -and (Test-Path -LiteralPath (Join-Path $candidate 'components') -PathType Container)) {
        $sourceComponents = Join-Path $candidate 'components'
    }
    $candidateInclude = Join-Path $candidate 'tc32_windows\tc32-elf\include'
    if (-not $newlibIncludeSource -and (Test-Path -LiteralPath $candidateInclude -PathType Container)) {
        $newlibIncludeSource = $candidateInclude
    }
}
$targetComponents = Join-Path $fw 'components'
if (-not (Test-Path -LiteralPath $targetComponents -PathType Container)) {
    if (-not $sourceComponents) {
        throw 'Telink SDK components are missing. Obtain an authorized SDK and set BOWTZ_TELINK_SDK_ROOT.'
    }
    Copy-Item -LiteralPath $sourceComponents -Destination $targetComponents -Recurse -Force
}
$newlibIncludeTarget = Join-Path $fw 'tc32_windows\tc32-elf\include'
function Restore-Tc32NewlibHeaders {
    if (-not $newlibIncludeSource -or -not (Test-Path -LiteralPath $newlibIncludeSource -PathType Container)) {
        $requiredLocal = @('stdint.h','newlib.h','machine\_default_types.h','machine\ieeefp.h','sys\config.h','sys\features.h')
        if (($requiredLocal | Where-Object { -not (Test-Path -LiteralPath (Join-Path $newlibIncludeTarget $_) -PathType Leaf) }).Count -eq 0) {
            Write-Host "[TC32] Using existing local Newlib sysroot: $newlibIncludeTarget" -ForegroundColor Green
            return
        }
        throw 'A complete TC32/Newlib sysroot is missing. Set BOWTZ_TELINK_SDK_ROOT to an authorized SDK snapshot.'
    }

    $sourceFiles = @(Get-ChildItem -LiteralPath $newlibIncludeSource -Recurse -File)
    if ($sourceFiles.Count -lt 50) {
        throw "Bundled TC32/Newlib include tree looks incomplete ($($sourceFiles.Count) files): $newlibIncludeSource"
    }

    New-Item -ItemType Directory -Force -Path $newlibIncludeTarget | Out-Null

    # Copy files one-by-one using explicit target file paths. This avoids the
    # ambiguous directory-container semantics of Copy-Item when a destination
    # directory already exists, and preserves the complete relative tree.
    foreach ($sourceFile in $sourceFiles) {
        $relativePath = $sourceFile.FullName.Substring($newlibIncludeSource.Length)
        while ($relativePath.StartsWith('\') -or $relativePath.StartsWith('/')) {
            $relativePath = $relativePath.Substring(1)
        }
        $targetFile = Join-Path $newlibIncludeTarget $relativePath
        $targetDir = Split-Path -Parent $targetFile
        New-Item -ItemType Directory -Force -Path $targetDir | Out-Null
        Copy-Item -LiteralPath $sourceFile.FullName -Destination $targetFile -Force

        $sourceHash = (Get-FileHash -LiteralPath $sourceFile.FullName -Algorithm SHA256).Hash
        $targetHash = (Get-FileHash -LiteralPath $targetFile -Algorithm SHA256).Hash
        if ($sourceHash -ne $targetHash) {
            throw "TC32/Newlib header copy hash mismatch: $relativePath"
        }
    }

    $requiredHeaders = @(
        'stdint.h',
        'newlib.h',
        'machine\_default_types.h',
        'machine\ieeefp.h',
        'sys\config.h',
        'sys\features.h'
    )
    foreach ($relativePath in $requiredHeaders) {
        $targetFile = Join-Path $newlibIncludeTarget $relativePath
        if (-not (Test-Path -LiteralPath $targetFile -PathType Leaf)) {
            throw "TC32/Newlib header repair did not create: $targetFile"
        }
    }

    Write-Host "[TC32] Repaired and SHA256-verified $($sourceFiles.Count) Newlib include files." -ForegroundColor Green
    Write-Host "       Sysroot include: $newlibIncludeTarget" -ForegroundColor DarkGray
}

# Repair an already-installed toolchain before dependency detection.
Restore-Tc32NewlibHeaders

$required = @(
    (Join-Path $fw 'makeit.exe'),
    (Join-Path $fw 'components\proj_lib\liblt_8258.a'),
    (Join-Path $fw 'components\drivers\8258\flash.c'),
    # makeit.exe is a MinGW-linked executable and needs these sibling DLLs.
    # Keep them in the Firmware root beside makeit.exe (not only in tc32_windows\bin).
    (Join-Path $fw 'libiconv-2.dll'),
    (Join-Path $fw 'libintl-8.dll'),
    (Join-Path $fw 'tc32_windows\bin\tc32-elf-gcc.exe'),
    (Join-Path $fw 'tc32_windows\bin\tc32-elf-ld.exe'),
    (Join-Path $fw 'tc32_windows\bin\tc32-elf-objcopy.exe'),
    (Join-Path $fw 'tc32_windows\bin\make.exe'),
    (Join-Path $newlibIncludeTarget 'stdint.h'),
    (Join-Path $newlibIncludeTarget 'newlib.h'),
    (Join-Path $newlibIncludeTarget 'machine\_default_types.h'),
    (Join-Path $newlibIncludeTarget 'machine\ieeefp.h'),
    (Join-Path $newlibIncludeTarget 'sys\config.h'),
    (Join-Path $newlibIncludeTarget 'sys\features.h'),
    (Join-Path $fw 'components\proj_lib\liblt_8258.a'),
    (Join-Path $fw 'make\makefile'),
    (Join-Path $fw 'static_src\boot.link')
)
if (($required | Where-Object { -not (Test-Path $_) }).Count -eq 0) {
    Write-Host '[TC32] Existing build dependencies detected; skipping download.' -ForegroundColor Green
    exit 0
}

# Pinned to a reviewed public ATC_TLSR_Paper source snapshot. The BOWTZ
# firmware README uses the same ATC/TLSR8359 makeit + TC32 + liblt_8258 path.
$commit = '3778d296f418c30b05310d86dafa4e3404071cb4'
$url = "https://github.com/atc1441/ATC_TLSR_Paper/archive/$commit.zip"
$tmpZip = Join-Path $env:TEMP "ATC_TLSR_Paper_$commit.zip"
$tmpDir = Join-Path $env:TEMP "ATC_TLSR_Paper_$commit"

Write-Host '[TC32] Downloading pinned ATC TLSR8359 build support package...' -ForegroundColor Cyan
Write-Host "       $url"
Invoke-WebRequest -Uri $url -OutFile $tmpZip -UseBasicParsing
if (Test-Path $tmpDir) { Remove-Item $tmpDir -Recurse -Force }
Expand-Archive -Path $tmpZip -DestinationPath $tmpDir -Force
$upstreamRoot = Get-ChildItem -Path $tmpDir -Directory | Select-Object -First 1
if (-not $upstreamRoot) { throw 'Upstream source archive did not contain a root directory.' }
$upFw = Join-Path $upstreamRoot.FullName 'Firmware'
if (-not (Test-Path (Join-Path $upFw 'makeit.exe'))) { throw 'Upstream makeit.exe not found.' }

# Copy only the target-build pieces absent from the provided BOWTZ source export.
Copy-Item (Join-Path $upFw 'makeit.exe') $fw -Force
# These two runtime DLLs live beside makeit.exe in the upstream package.
# Omitting them can make Windows terminate makeit.exe with 0xC0000135
# (reported by cmd.exe as exit code -1073741515).
foreach ($dll in @('libiconv-2.dll', 'libintl-8.dll')) {
    $sourceDll = Join-Path $upFw $dll
    if (-not (Test-Path $sourceDll)) { throw "Required TC32 runtime DLL not found upstream: $dll" }
    Copy-Item $sourceDll $fw -Force
}
$destTc32 = Join-Path $fw 'tc32_windows'
if (Test-Path $destTc32) { Remove-Item $destTc32 -Recurse -Force }
Copy-Item (Join-Path $upFw 'tc32_windows') $destTc32 -Recurse -Force
# The upstream archive's Windows Newlib sysroot is incomplete; restore and
# hash-verify the complete matching include tree before invoking makeit.exe.
Restore-Tc32NewlibHeaders
New-Item -ItemType Directory -Force -Path (Join-Path $fw 'components\proj_lib') | Out-Null
Copy-Item (Join-Path $upFw 'components\proj_lib\liblt_8258.a') (Join-Path $fw 'components\proj_lib') -Force
Copy-Item (Join-Path $upFw 'make\makefile') (Join-Path $fw 'make') -Force
Copy-Item (Join-Path $upFw 'static_src\boot.link') (Join-Path $fw 'static_src') -Force

$missing = $required | Where-Object { -not (Test-Path $_) }
if ($missing.Count -gt 0) {
    $missing | ForEach-Object { Write-Host "[MISSING] $_" -ForegroundColor Red }
    throw 'TC32 dependency bootstrap did not produce every required file.'
}
if (-not (Get-Command python -ErrorAction SilentlyContinue)) { throw 'Python 3 was not found in PATH. Install Python 3 and retry.' }
Write-Host '[TC32] Build support files installed.' -ForegroundColor Green
Write-Host '[TC32] Note: this imports the upstream B85/TLSR8258 library used by the BOWTZ README; it is not an independently certified TLSR8359 library revision.' -ForegroundColor Yellow
