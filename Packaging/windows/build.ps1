param(
    [Parameter(Mandatory)] [string] $Bundle,
    [Parameter(Mandatory)] [string] $OutDir,
    [string] $Iscc = "${env:ProgramFiles}\Inno Setup 7\ISCC.exe"
)

$ErrorActionPreference = 'Stop'
$bundlePath = (Resolve-Path -LiteralPath $Bundle).Path
if ((Split-Path -Leaf $bundlePath) -cne 'WAWA PANDA.vst3') {
    throw "Expected the WAWA PANDA.vst3 bundle: $bundlePath"
}

# 验证完整 VST3 包，避免仅发布主二进制文件。
$required = @(
    'Contents\Resources\moduleinfo.json'
    'Contents\x86_64-win\WAWA PANDA.vst3'
    'Contents\x86_64-win\onnxruntime.dll'
    'Contents\x86_64-win\onnxruntime_providers_shared.dll'
    'Contents\x86_64-win\WawaCameraLicenses\ONNXRuntime.txt'
    'Contents\x86_64-win\WawaCameraLicenses\Noto-Sans-CJK.txt'
)
foreach ($file in $required) {
    if (-not (Test-Path -LiteralPath (Join-Path $bundlePath $file) -PathType Leaf)) {
        throw "Incomplete VST3 bundle. Missing $file"
    }
}

$manifest = Get-Content -LiteralPath (Join-Path $bundlePath $required[0]) -Raw | ConvertFrom-Json
$version = $manifest.Version
if ($version -notmatch '^\d+\.\d+\.\d+$') {
    throw "Unexpected VST3 version: $version"
}

$compiler = (Resolve-Path -LiteralPath $Iscc).Path
$outputPath = (New-Item -ItemType Directory -Force -Path $OutDir).FullName
$prefix = "WAWA-PANDA-$version-Windows-x64"
$installer = Join-Path $outputPath "$prefix-Setup.exe"
$archive = Join-Path $outputPath "$prefix-VST3.zip"

& $compiler "/DBundleDir=$bundlePath" "/DOutputPath=$outputPath" "/DPluginVersion=$version" (Join-Path $PSScriptRoot 'WawaPanda.iss')
if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $installer -PathType Leaf)) {
    throw "Inno Setup did not create the installer (exit $LASTEXITCODE)."
}

Compress-Archive -LiteralPath $bundlePath -DestinationPath $archive -Force
@($installer, $archive) | ForEach-Object {
    $hash = (Get-FileHash -LiteralPath $_ -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $(Split-Path -Leaf $_)"
} | Set-Content -LiteralPath (Join-Path $outputPath 'SHA256SUMS-Windows.txt') -Encoding ascii
