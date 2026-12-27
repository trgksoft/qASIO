<#
.SYNOPSIS
Builds and tests the driver, then packs the installer. CI runs these same steps.

.EXAMPLE
.\Tools\build.ps1              # everything
.\Tools\build.ps1 x64          # build and test one architecture
.\Tools\build.ps1 installer    # pack what is already built
#>
param(
    [ValidateSet('x86', 'x64', 'installer')]
    [string[]]$Step = @('x86', 'x64', 'installer')
)

$ErrorActionPreference = 'Stop'

function Assert-ExitCode($what) {
    if ($LASTEXITCODE -ne 0) { throw "$what failed (exit code $LASTEXITCODE)" }
}

function Build-Driver($arch) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'Visual Studio 2022 C++ tools not found' }
    $msvcArch = if ($arch -eq 'x64') { 'amd64' } else { 'x86' }

    # Both architectures write test_main.exe to the same path, so Ninja could keep the other one's.
    Remove-Item Build-RelWithDebInfo\test_main.exe -ErrorAction Ignore

    # In cmd, so that the compiler environment of one architecture doesn't leak into the next.
    cmd /c "call `"$vs\Common7\Tools\VsDevCmd.bat`" -no_logo -arch=$msvcArch -host_arch=amd64 && cmake -S . -B build/$arch -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build/$arch --target BuildAll test_main"
    Assert-ExitCode "$arch build"

    .\Build-RelWithDebInfo\test_main.exe
    Assert-ExitCode "$arch unit tests"
}

function Build-Installer {
    $iscc = "${env:ProgramFiles(x86)}", $env:ProgramFiles, "$env:LOCALAPPDATA\Programs" |
            ForEach-Object { "$_\Inno Setup 6\ISCC.exe" } | Where-Object { Test-Path $_ } | Select-Object -First 1
    if (-not $iscc) { throw 'Inno Setup 6 not found' }
    & $iscc /Qp InnoSetup\qASIO.iss
    Assert-ExitCode 'Installer build'
}

Push-Location (Split-Path $PSScriptRoot)
try {
    foreach ($name in $Step) {
        Write-Host "== $name"
        if ($name -eq 'installer') { Build-Installer } else { Build-Driver $name }
    }
} finally {
    Pop-Location
}
