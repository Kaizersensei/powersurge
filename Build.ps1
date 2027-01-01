# Rebuild the one test-ready PowerSurge installation. Signed: President.
# Builds a clean starter project from source; previous build content is not carried forward.
[CmdletBinding()]
param(
    [string] $SdkRoot = $env:POWERSURGE_SDK,
    [switch] $ConfigureOnly
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($PSScriptRoot).TrimEnd([IO.Path]::DirectorySeparatorChar)
$output = [IO.Path]::GetFullPath((Join-Path $root 'build'))
$expected = $root + [IO.Path]::DirectorySeparatorChar + 'build'
if (-not [string]::Equals($output, $expected, [StringComparison]::OrdinalIgnoreCase)) { throw 'Refusing unexpected build output path.' }
if ((Get-Item -LiteralPath $root -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'The repository root is a link; refusing to replace build.' }
. (Join-Path $root 'cmake/BuildVersion.ps1')
$cache = Join-Path $root 'out/native/CMakeCache.txt'
function CacheValue([string] $key) {
    if (-not (Test-Path -LiteralPath $cache -PathType Leaf)) { return $null }
    $match = Select-String -LiteralPath $cache -Pattern ('^' + [regex]::Escape($key) + ':[^=]*=(.*)$') | Select-Object -First 1
    if ($match) { return $match.Matches[0].Groups[1].Value }
    return $null
}
function Run([string] $program, [string[]] $arguments) {
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "$program failed with exit code $LASTEXITCODE." }
}
$logDir = Join-Path $root 'out'
New-Item -ItemType Directory -Path $logDir -Force | Out-Null
$buildLog = Join-Path $logDir 'build.log'
$versionHeader = Join-Path $root 'src/core/powersurge_version.h'
$versionState = Join-Path $logDir 'version-state.json'
$buildLock = [IO.File]::Open((Join-Path $logDir 'build-version.lock'),[IO.FileMode]::OpenOrCreate,[IO.FileAccess]::ReadWrite,[IO.FileShare]::None)
$versionChanged = $false; $versionCommitted = $false; $originalVersionBytes = $null; $preparedHeader = $null
Start-Transcript -LiteralPath $buildLog -Force | Out-Null
Push-Location -LiteralPath $root
try {
    Write-Host "Build output is recorded in $buildLog"
    $oldEnvironment = @{}
    foreach ($name in 'PATH','TMP','TEMP','TMPDIR','CMAKE_BUILD_PARALLEL_LEVEL') {
        $oldEnvironment[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
    }
    . (Join-Path $root 'cmake/NativeTools.ps1')
    Write-Host 'Configuring PowerSurge...'
    Run 'cmake' $configureArguments
    if ($ConfigureOnly) { return }
    $originalVersionBytes = [IO.File]::ReadAllBytes($versionHeader)
    $originalHeader = [Text.Encoding]::UTF8.GetString($originalVersionBytes).TrimStart([char]0xFEFF)
    $version = Get-PowerSurgeVersion $originalHeader
    $fingerprint = Get-PowerSurgeSourceFingerprint $root
    $installedInfo = $null; $previousVersion = $null
    $installedInfoPath = Join-Path $output 'build-info.json'
    if (Test-Path -LiteralPath $installedInfoPath -PathType Leaf) { try { $installedInfo = Get-Content -LiteralPath $installedInfoPath -Raw | ConvertFrom-Json } catch { Write-Warning 'Existing build information is unreadable; its source version cannot be verified.' } }
    if ($installedInfo -and $installedInfo.source_fingerprint -match '^[0-9a-f]{64}$' -and $installedInfo.version) { $previousVersion = $installedInfo }
    if (-not $previousVersion -and (Test-Path -LiteralPath $versionState -PathType Leaf)) {
        try {
            $cachedVersion = Get-Content -LiteralPath $versionState -Raw | ConvertFrom-Json
            if ($cachedVersion.source_fingerprint -match '^[0-9a-f]{64}$' -and $cachedVersion.version -and (-not $installedInfo -or $installedInfo.version -eq $cachedVersion.version)) { $previousVersion = $cachedVersion }
        } catch { Write-Warning 'Local version state is unreadable; the build will use the conservative first-build policy.' }
    }
    if (-not $previousVersion -and $installedInfo -and $installedInfo.version -match '^\d+\.\d+\.\d+(?:-[abc]\d+)?$') { $previousVersion = [pscustomobject]@{ version=$installedInfo.version; source_fingerprint='' } }
    $hasInstalledBuild = Test-Path -LiteralPath (Join-Path $output 'powersurge.exe') -PathType Leaf
    $decision = Select-PowerSurgeVersion $version $fingerprint $previousVersion $hasInstalledBuild
    $preparedHeader = $originalHeader
    if ($decision.increment) {
        $preparedHeader = Set-PowerSurgeVersionSerial $originalHeader $decision.serial
        if ([IO.File]::ReadAllText($versionHeader).TrimStart([char]0xFEFF) -ne $originalHeader) { throw "The version header changed while preparing the build." }
        Write-PowerSurgeFileAtomically $versionHeader ([Text.UTF8Encoding]::new($false).GetBytes($preparedHeader))
        $versionChanged = $true
    }
    $version = Get-PowerSurgeVersion $preparedHeader
    Write-Host "Building PowerSurge $($version.STRING): $($decision.reason)."
    Write-Host 'Compiling changed source...'
    Run 'cmake' @('--build', '--preset', 'native', '--target', 'opensurge')
    $exe = Join-Path $root 'out/native/opensurge.exe'
    if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Compiled engine executable is missing.' }
    $compiler = CacheValue 'CMAKE_C_COMPILER'
    $objdump = CacheValue 'CMAKE_OBJDUMP'
    $strip = CacheValue 'CMAKE_STRIP'
    if (-not $compiler -or -not $objdump -or -not $strip -or -not (Test-Path -LiteralPath $compiler -PathType Leaf) -or -not (Test-Path -LiteralPath $objdump -PathType Leaf) -or -not (Test-Path -LiteralPath $strip -PathType Leaf)) { throw 'Configured compiler, objdump or strip is missing; check the CMake toolchain.' }
    Write-Host 'Checking packaged content before replacing build/... '
    Run 'cmake' @("-DPS_SOURCE=$root", '-P', (Join-Path $root 'cmake/CheckContent.cmake'))
    # Stage on the same volume. The previous installation remains a separate recovery backup.
    $backupRoot = Join-Path (Split-Path -Parent $root) 'PowerSurge-Backups'
    New-Item -ItemType Directory -Path $backupRoot -Force | Out-Null
    if ((Get-Item -LiteralPath $backupRoot -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Backup root is a link; refusing replacement.' }
    $serial = Get-Date -Format 'yyyy-MM-dd_HHmmss_fff'
    $stage = Join-Path $backupRoot ('staging-' + $serial)
    $previous = Join-Path $backupRoot ('previous-build-' + $serial)
    if ((Test-Path -LiteralPath $stage) -or (Test-Path -LiteralPath $previous)) { throw 'Staging/backup name already exists.' }
    if (Test-Path -LiteralPath $output) {
        $item = Get-Item -LiteralPath $output -Force
        if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'build is not an ordinary directory; refusing replacement.' }
        if (-not [string]::Equals([IO.Path]::GetFullPath($item.FullName).TrimEnd('\'), $expected.TrimEnd('\'), [StringComparison]::OrdinalIgnoreCase)) { throw 'Unexpected build path.' }
        if (Get-Process -Name 'powersurge' -ErrorAction SilentlyContinue) { throw 'Close running PowerSurge instances before rebuilding.' }
    }
    Write-Host 'Staging a clean project from source...'
    $params = @("-DPS_EXE=$exe", "-DPS_SOURCE=$root", "-DPS_OUTPUT=$stage", "-DPS_DLLDIR=$(Split-Path -Parent $compiler)", "-DPS_OBJDUMP=$objdump", "-DPS_STRIP=$strip", '-P', (Join-Path $root 'cmake/Portable.cmake'))
    Run 'cmake' $params
    if (-not (Test-Path -LiteralPath (Join-Path $stage 'powersurge.exe') -PathType Leaf)) { throw 'Staging did not produce powersurge.exe; current build retained.' }
    if ((Get-PowerSurgeSourceFingerprint $root) -ne $fingerprint) { throw 'Code changed during the build; the staged build was not installed. Retry with a stable source tree.' }
    if ([IO.File]::ReadAllText($versionHeader).TrimStart([char]0xFEFF) -ne $preparedHeader) { throw 'The version header changed during the build; the staged build was not installed.' }
    $stageInfoPath = Join-Path $stage 'build-info.json'
    $stageInfo = Get-Content -LiteralPath $stageInfoPath -Raw | ConvertFrom-Json
    if ($stageInfo.version -ne $version.STRING) { throw 'Staged build version does not match the compiled source version.' }
    $stageInfo | Add-Member -NotePropertyName 'source_fingerprint' -NotePropertyValue $fingerprint -Force
    [IO.File]::WriteAllText($stageInfoPath,($stageInfo | ConvertTo-Json -Depth 8) + [Environment]::NewLine,[Text.UTF8Encoding]::new($false))
    $projectCheck = Get-Content -LiteralPath (Join-Path $stage 'powersurge.project.json') -Raw | ConvertFrom-Json
    $indexCheck = Get-Content -LiteralPath (Join-Path $stage 'database/project.json') -Raw | ConvertFrom-Json
    if ($projectCheck.kind -ne 'powersurge-project' -or $projectCheck.format -ne 2 -or $projectCheck.id -ne $indexCheck.project_id) { throw 'Staged project and database identities do not match; current build retained.' }
    $entryRecords = @($indexCheck.records | Where-Object { $_.id -eq $projectCheck.entry_level })
    if ($entryRecords.Count -ne 1 -or -not $entryRecords[0].file) { throw 'Starter entry level is absent or ambiguous; current build retained.' }
    $dbRoot = [IO.Path]::GetFullPath((Join-Path $stage 'database')).TrimEnd('\') + '\'
    $recordPath = [IO.Path]::GetFullPath((Join-Path $dbRoot $entryRecords[0].file))
    if (-not $recordPath.StartsWith($dbRoot,[StringComparison]::OrdinalIgnoreCase) -or -not (Test-Path -LiteralPath $recordPath -PathType Leaf)) { throw 'Starter entry record is unavailable; current build retained.' }
    $record = Get-Content -LiteralPath $recordPath -Raw | ConvertFrom-Json
    if ($record.kind -ne 'level' -or -not $record.scene) { throw 'Starter entry is not a level; current build retained.' }
    $stageRoot = [IO.Path]::GetFullPath($stage).TrimEnd('\') + '\'
    $scenePath = [IO.Path]::GetFullPath((Join-Path $stageRoot $record.scene))
    if (-not $scenePath.StartsWith($stageRoot,[StringComparison]::OrdinalIgnoreCase) -or -not (Test-Path -LiteralPath $scenePath -PathType Leaf)) { throw 'Starter entry scene is unavailable; current build retained.' }
    if (Test-Path -LiteralPath $output) {
        if (Get-Process -Name 'powersurge' -ErrorAction SilentlyContinue) { throw 'PowerSurge started during staging; current build retained.' }
        try { Move-Item -LiteralPath $output -Destination $previous }
        catch { throw "Could not move the existing build: $($_.Exception.Message). The existing build is unchanged; close programs using it and retry." }
    }
    try { Move-Item -LiteralPath $stage -Destination $output }
    catch { if ((Test-Path -LiteralPath $previous) -and -not (Test-Path -LiteralPath $output)) { Move-Item -LiteralPath $previous -Destination $output }; throw }
    $versionCommitted = $true
    try {
        $state = @{ version=$version.STRING; source_fingerprint=$fingerprint } | ConvertTo-Json
        $stateTemp = $versionState + '.tmp'
        [IO.File]::WriteAllText($stateTemp,$state + [Environment]::NewLine,[Text.UTF8Encoding]::new($false))
        if (Test-Path -LiteralPath $versionState -PathType Leaf) { Write-PowerSurgeFileAtomically $versionState ([IO.File]::ReadAllBytes($stateTemp)); [IO.File]::Delete($stateTemp) } else { [IO.File]::Move($stateTemp,$versionState) }
    } catch { Write-Warning "Build succeeded, but local version state could not be written. The installed build metadata retains the fingerprint: $($_.Exception.Message)" }
    if (Test-Path -LiteralPath $previous) { Write-Host "Previous build retained separately at $previous" }
    Write-Host "Ready: $(Join-Path $output 'powersurge.exe')"

} finally {
    if ($versionChanged -and -not $versionCommitted -and $null -ne $originalVersionBytes) {
        try {
            if ([IO.File]::ReadAllText($versionHeader).TrimStart([char]0xFEFF) -eq $preparedHeader) { Write-PowerSurgeFileAtomically $versionHeader $originalVersionBytes; Write-Host 'Unsuccessful build: restored the previous version number.' }
            else { Write-Warning 'The version header changed externally; it was not overwritten during recovery.' }
        } catch { Write-Warning "Could not restore the version header: $($_.Exception.Message)" }
    }
    foreach ($name in $oldEnvironment.Keys) {
        [Environment]::SetEnvironmentVariable($name, $oldEnvironment[$name], 'Process')
    }
    Pop-Location; Stop-Transcript | Out-Null; $buildLock.Dispose()
}
