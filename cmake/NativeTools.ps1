# Native build environment for Build.ps1. Signed: President.
if (!$SdkRoot) { $SdkRoot = Join-Path (Split-Path -Parent $root) 'PowerSurge-SDK' }
$sdk = [IO.Path]::GetFullPath($SdkRoot).Replace('\','/').TrimEnd('/')
$bin = "$sdk/ucrt64/bin"
$scriptLib = "$sdk/surgescript/lib/libsurgescript-static.a"
foreach ($path in @('gcc','g++','cmake','ninja','windres','objdump','strip') | ForEach-Object { "$bin/$_.exe" }) {
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "Missing $path. Run python cmake/InstallToolchain.py or set POWERSURGE_SDK to the installed SDK."
    }
}
foreach ($path in $scriptLib, "$sdk/surgescript/include/surgescript.h") {
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Missing $path. Run python cmake/InstallToolchain.py." }
}
$env:PATH = "$bin;$env:PATH"
$workTemp = Join-Path $logDir 'temp'
New-Item -ItemType Directory -Force -Path $workTemp | Out-Null
$env:TMP = $env:TEMP = $env:TMPDIR = $workTemp
if (!$env:CMAKE_BUILD_PARALLEL_LEVEL) { $env:CMAKE_BUILD_PARALLEL_LEVEL = '5' }
foreach ($component in 'liblto_plugin.dll','cc1','cc1plus') {
    $location = & "$bin/gcc.exe" "-print-prog-name=$component"
    if ($component -eq 'liblto_plugin.dll') { $location = & "$bin/gcc.exe" "-print-file-name=$component" }
    if ($LASTEXITCODE -ne 0 -or !$location -or !(Test-Path -LiteralPath $location -PathType Leaf)) {
        throw "Incomplete GCC installation ($component). Run python cmake/InstallToolchain.py."
    }
}
Write-Host "Using SDK $sdk"
$tools = [ordered]@{
    CMAKE_C_COMPILER = "$bin/gcc.exe"
    CMAKE_CXX_COMPILER = "$bin/g++.exe"
    CMAKE_MAKE_PROGRAM = "$bin/ninja.exe"
    CMAKE_RC_COMPILER = "$bin/windres.exe"
    LSURGESCRIPT = $scriptLib
    SURGESCRIPT_INCDIR = "$sdk/surgescript/include"
}
$configureArguments = @('--preset','native',"-DCMAKE_PREFIX_PATH=$sdk/surgescript;$sdk/ucrt64")
$refresh = (Test-Path -LiteralPath $cache) -and ((CacheValue 'CMAKE_HOME_DIRECTORY') -ne $root.Replace('\','/'))
foreach ($key in $tools.Keys) {
    if ((Test-Path -LiteralPath $cache) -and (CacheValue $key) -ne $tools[$key]) { $refresh = $true }
    $configureArguments += "-D$key=$($tools[$key])"
}
if ($refresh) {
    Write-Host 'Toolchain or project location changed. Reconfiguring the native cache.'
    $configureArguments += '--fresh'
}
