[CmdletBinding()]
param(
    [ValidateSet('x64')]
    [string] $Target = 'x64',
    [ValidateSet('Debug', 'RelWithDebInfo', 'Release', 'MinSizeRel')]
    [string] $Configuration = 'RelWithDebInfo',
    [switch] $Package
)

$ErrorActionPreference = 'Stop'

if ( $DebugPreference -eq 'Continue' ) {
    $VerbosePreference = 'Continue'
    $InformationPreference = 'Continue'
}

if ( $env:CI -eq $null ) {
    throw "Package-Windows.ps1 requires CI environment"
}

if ( ! ( [System.Environment]::Is64BitOperatingSystem ) ) {
    throw "Packaging script requires a 64-bit system to build and run."
}

if ( $PSVersionTable.PSVersion -lt '7.2.0' ) {
    Write-Warning 'The packaging script requires PowerShell Core 7. Install or upgrade your PowerShell version: https://aka.ms/pscore6'
    exit 2
}

function Find-InnoSetupCompiler {
    $cmd = Get-Command iscc -ErrorAction SilentlyContinue
    if ( $cmd ) { return $cmd.Source }

    $candidates = @(
        "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
        "${env:ProgramFiles}\Inno Setup 6\ISCC.exe"
    )
    foreach ( $c in $candidates ) {
        if ( Test-Path -LiteralPath $c ) { return $c }
    }
    return $null
}

function Package {
    trap {
        Write-Error $_
        exit 2
    }

    $ProjectRoot   = Resolve-Path -Path "$PSScriptRoot/../.."
    $BuildSpecFile = "${ProjectRoot}/buildspec.json"

    $UtilityFunctions = Get-ChildItem -Path $PSScriptRoot/utils.pwsh/*.ps1 -Recurse
    foreach( $Utility in $UtilityFunctions ) {
        Write-Debug "Loading $($Utility.FullName)"
        . $Utility.FullName
    }

    $BuildSpec      = Get-Content -Path ${BuildSpecFile} -Raw | ConvertFrom-Json
    $ProductName    = $BuildSpec.name
    $DisplayName    = if ( $BuildSpec.displayName ) { $BuildSpec.displayName } else { $ProductName }
    $ProductVersion = $BuildSpec.version
    $Publisher      = if ( $BuildSpec.author ) { $BuildSpec.author } else { "seebooya" }
    $Website        = if ( $BuildSpec.website ) { $BuildSpec.website } else { "https://github.com/seebooya/obs-desktop-app-mixer" }

    $NumericBase = ($ProductVersion -split '-')[0]
    $NumericParts = @($NumericBase -split '\.')
    while ( $NumericParts.Count -lt 4 ) { $NumericParts += '0' }
    $NumericVersion = ($NumericParts[0..3] -join '.')

    $ReleaseDir  = Join-Path $ProjectRoot "release"
    $InstallRoot = Join-Path $ReleaseDir "${Configuration}\${ProductName}"
    if ( -not (Test-Path -LiteralPath $InstallRoot) ) {
        throw "Installed plugin directory not found: $InstallRoot"
    }

    $OutputName    = "${ProductName}-${ProductVersion}-windows-${Target}"
    $ZipPath       = Join-Path $ReleaseDir "${OutputName}.zip"
    $InstallerBase = "${OutputName}-installer"
    $InstallerPath = Join-Path $ReleaseDir "${InstallerBase}.exe"

    Remove-Item -Path (Join-Path $ReleaseDir "${ProductName}-*-windows-*.zip") -ErrorAction SilentlyContinue
    Remove-Item -Path (Join-Path $ReleaseDir "${ProductName}-*-windows-*-installer.exe") -ErrorAction SilentlyContinue

    # 1. Stage clean portable plugin layout (DLL + locales + LICENSE only — no .bat scripts, no .pdb)
    $StageRoot = Join-Path $ReleaseDir "stage-portable"
    $StageApp  = Join-Path $StageRoot $ProductName
    if ( Test-Path -LiteralPath $StageRoot ) {
        Remove-Item -LiteralPath $StageRoot -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path (Join-Path $StageApp "bin\64bit"), (Join-Path $StageApp "data") | Out-Null

    $DllSrc = Join-Path $InstallRoot "bin\64bit\${ProductName}.dll"
    if ( -not (Test-Path -LiteralPath $DllSrc) ) {
        throw "Built plugin DLL not found: $DllSrc"
    }
    Copy-Item -LiteralPath $DllSrc -Destination (Join-Path $StageApp "bin\64bit\${ProductName}.dll") -Force

    $DataSrc = Join-Path $InstallRoot "data"
    if ( Test-Path -LiteralPath $DataSrc ) {
        Copy-Item -Path (Join-Path $DataSrc "*") -Destination (Join-Path $StageApp "data") -Recurse -Force
    }

    $LicensePath = Join-Path $ProjectRoot "LICENSE"
    if ( Test-Path -LiteralPath $LicensePath ) {
        Copy-Item -LiteralPath $LicensePath -Destination (Join-Path $StageApp "LICENSE") -Force
    }

    Log-Group "Creating clean portable ZIP (${OutputName}.zip)..."
    Compress-Archive -Path $StageApp -DestinationPath $ZipPath -CompressionLevel Optimal -Force -Verbose:($Env:CI -ne $null)
    Log-Group

    # 2. Build standard Inno Setup 6 .exe installer
    if ( $Package ) {
        Log-Group "Building Inno Setup installer (${InstallerBase}.exe)..."
        $Iscc = Find-InnoSetupCompiler
        if ( -not $Iscc ) {
            Write-Host "Inno Setup not found on runner — installing via Chocolatey..."
            Invoke-External choco install innosetup -y --no-progress
            $Iscc = Find-InnoSetupCompiler
        }
        if ( -not $Iscc ) {
            throw "Inno Setup compiler (ISCC.exe) could not be located."
        }

        $IssScript = Join-Path $ProjectRoot "cmake\windows\resources\installer-Windows.iss"
        if ( -not (Test-Path -LiteralPath $IssScript) ) {
            throw "Inno Setup script not found: $IssScript"
        }

        $IsccArgs = @(
            "/DMyAppName=${ProductName}",
            "/DMyAppDisplayName=${DisplayName}",
            "/DMyAppVersion=${ProductVersion}",
            "/DMyAppNumericVersion=${NumericVersion}",
            "/DMyAppPublisher=${Publisher}",
            "/DMyAppURL=${Website}",
            "/DSourceDir=${StageApp}",
            "/DLicensePath=${LicensePath}",
            "/DOutputDir=${ReleaseDir}",
            "/DOutputBaseFilename=${InstallerBase}",
            $IssScript
        )
        Invoke-External $Iscc @IsccArgs

        if ( -not (Test-Path -LiteralPath $InstallerPath) ) {
            throw "Expected Inno Setup installer was not created: $InstallerPath"
        }
        Log-Group
    }

    if ( Test-Path -LiteralPath $StageRoot ) {
        Remove-Item -LiteralPath $StageRoot -Recurse -Force
    }
}

Package
