param(
    [string]$SdkDirectory = "$PSScriptRoot/../earthworks-mod/external/TesmioLoader/src",
    [string]$VisualStudio = "${env:ProgramFiles}/Microsoft Visual Studio/2022/Community"
)

$ErrorActionPreference = 'Stop'
$sdk = (Resolve-Path -LiteralPath $SdkDirectory).Path
if (-not (Test-Path -LiteralPath (Join-Path $sdk 'tesmio_api.h') -PathType Leaf)) {
    throw 'Set SdkDirectory to the directory that contains the TesmioLoader API 4 header.'
}

Import-Module (Join-Path $VisualStudio 'Common7/Tools/Microsoft.VisualStudio.DevShell.dll')
Enter-VsDevShell -VsInstallPath $VisualStudio -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64'

$outputDirectory = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Path $outputDirectory -Force | Out-Null
Push-Location -LiteralPath $outputDirectory
try {
    & ml64.exe /nologo /c /Fofield_clip_thunk.obj (Join-Path $PSScriptRoot 'src/field_clip_thunk.asm')
    if ($LASTEXITCODE -ne 0) {
        throw "The assembler returned exit code $LASTEXITCODE."
    }
    & cl.exe /nologo /LD /MT /O2 /std:c++20 /EHsc /W4 /WX /permissive- /DWIN32_LEAN_AND_MEAN /DNOMINMAX "/I$sdk" /FeCustomFields.dll (Join-Path $PSScriptRoot 'src/field_probe.cpp') (Join-Path $PSScriptRoot 'src/field_shape.cpp') (Join-Path $PSScriptRoot 'src/field_drawing.cpp') (Join-Path $PSScriptRoot 'src/field_store.cpp') (Join-Path $PSScriptRoot 'src/field_snapshot.cpp') field_clip_thunk.obj user32.lib bcrypt.lib
    if ($LASTEXITCODE -ne 0) {
        throw "The compiler returned exit code $LASTEXITCODE."
    }
    $buildConfig = Join-Path $outputDirectory 'CustomFields.ini'
    if (-not (Test-Path -LiteralPath $buildConfig)) {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'CustomFields.ini') -Destination $buildConfig
    }
}
finally {
    Pop-Location
}
