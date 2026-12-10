# Rebuild the one test-ready PowerSurge installation. Signed: President.
# Existing user files and build/images are preserved; the previous installation is retained as a backup.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($PSScriptRoot).TrimEnd([IO.Path]::DirectorySeparatorChar)
$output = [IO.Path]::GetFullPath((Join-Path $root 'build'))
$expected = $root + [IO.Path]::DirectorySeparatorChar + 'build'
if (-not [string]::Equals($output, $expected, [StringComparison]::OrdinalIgnoreCase)) { throw 'Refusing unexpected build output path.' }
if ((Get-Item -LiteralPath $root -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'The repository root is a link; refusing to replace build.' }
$cache = Join-Path $root 'out/native/CMakeCache.txt'
function CacheValue([string] $key) {
    if (-not (Test-Path -LiteralPath $cache -PathType Leaf)) { return $null }
    $match = Select-String -LiteralPath $cache -Pattern ('^' + [regex]::Escape($key) + ':[^=]*=(.*)$') | Select-Object -First 1
    if ($match) { return $match.Matches[0].Groups[1].Value }
    return $null
}
$compiler = CacheValue 'CMAKE_C_COMPILER'
if ($compiler -and (Test-Path -LiteralPath $compiler -PathType Leaf)) {
    $env:PATH = (Split-Path -Parent $compiler) + [IO.Path]::PathSeparator + $env:PATH
}
foreach ($tool in @('cmake', 'ninja', 'gcc', 'g++')) {
    if (-not (Get-Command $tool -CommandType Application -ErrorAction SilentlyContinue)) {
        throw "Required tool '$tool' not found. Put the MSYS2 UCRT64 toolchain, CMake and Ninja on PATH."
    }
}
function Run([string] $program, [string[]] $arguments) {
    & $program @arguments
    if ($LASTEXITCODE -ne 0) { throw "$program failed with exit code $LASTEXITCODE." }
}
$logDir = Join-Path $root 'out'
New-Item -ItemType Directory -Path $logDir -Force | Out-Null
$buildLog = Join-Path $logDir 'build.log'
Start-Transcript -LiteralPath $buildLog -Force | Out-Null
Push-Location -LiteralPath $root
try {
    Write-Host "Build output is recorded in $buildLog"
    Write-Host 'Configuring PowerSurge...'
    Run 'cmake' @('--preset', 'native')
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
    # Stage beside the repository on the same volume. Never replace the current
    # installation until assembly and preservation have both succeeded.
    $backupRoot = Join-Path (Split-Path -Parent $root) 'PowerSurge-Backups'
    New-Item -ItemType Directory -Force -Path $backupRoot | Out-Null
    if ((Get-Item -LiteralPath $backupRoot -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Backup root is a link; refusing replacement.' }
    $serial = Get-Date -Format 'yyyy-MM-dd_HHmmss_fff'
    $stage = Join-Path $backupRoot ('staging-' + $serial)
    $previous = Join-Path $backupRoot ('previous-build-' + $serial)
    if ((Test-Path -LiteralPath $stage) -or (Test-Path -LiteralPath $previous)) { throw 'Staging/backup name already exists.' }
    $preserve = [Collections.Generic.List[object]]::new()
    $snapshot = @{}
    if (Test-Path -LiteralPath $output) {
        $item = Get-Item -LiteralPath $output -Force
        if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'build is not an ordinary directory; refusing replacement.' }
        $actual = [IO.Path]::GetFullPath($item.FullName)
        if (-not [string]::Equals($actual.TrimEnd('\'), $expected.TrimEnd('\'), [StringComparison]::OrdinalIgnoreCase)) { throw 'Unexpected build path.' }
        $links = Get-ChildItem -LiteralPath $actual -Force -Recurse | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint } | Select-Object -First 1
        if ($links) { throw "build contains a link ($($links.FullName)); refusing replacement." }
        if (Get-Process -Name 'powersurge' -ErrorAction SilentlyContinue) { throw 'Close running PowerSurge instances before rebuilding.' }
        $owned = @{}
        $marker = Join-Path $actual '.content-stage-v1.txt'
        if (Test-Path -LiteralPath $marker -PathType Leaf) {
            $lines = Get-Content -LiteralPath $marker
            if ($lines.Count -lt 1 -or $lines[0] -ne 'PowerSurge content staging v1') { throw 'Unrecognized content ownership; current build retained.' }
            foreach ($line in $lines | Select-Object -Skip 1) {
                if (-not $line) { continue }
                if ($line -notmatch '^([0-9a-f]{64})\|(.+)$') { throw 'Invalid content ownership record; current build retained.' }
                $owned[$Matches[2].Replace('/','\')] = $Matches[1]
            }
        } else { throw 'Current build has no content ownership record; current build retained.' }
        $sourceFiles = @(Get-ChildItem -LiteralPath $actual -Force -File -Recurse)
        $sourceCount = $sourceFiles.Count
        $sourceDirs = @(Get-ChildItem -LiteralPath $actual -Force -Directory -Recurse)
        $directorySnapshot = @{}
        foreach ($directory in $sourceDirs) { $directorySnapshot[$directory.FullName.Substring($actual.Length).TrimStart('\')] = $true }
        foreach ($file in $sourceFiles) {
            $relative = $file.FullName.Substring($actual.Length).TrimStart('\')
            $reserved = $relative -notmatch '\\' -and $relative -match '^(powersurge\.exe|.*\.dll|\.strip-state|\.content-stage-v1\.txt|build-info\.json|dependency-packages\.json)$'
            $hash = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
            $snapshot[$relative] = $hash
            if ($reserved) { continue }
            $keep = $relative -match '(^|\\)images\\' -or -not $owned.ContainsKey($relative) -or $owned[$relative] -ine $hash
            if ($keep) { $preserve.Add([pscustomobject]@{ Relative=$relative; Source=$file.FullName; Hash=$hash }) }
        }
    }
    Write-Host 'Staging fresh runtime and assets outside the current build...'
    $params = @("-DPS_EXE=$exe", "-DPS_SOURCE=$root", "-DPS_OUTPUT=$stage", "-DPS_DLLDIR=$(Split-Path -Parent $compiler)", "-DPS_OBJDUMP=$objdump", "-DPS_STRIP=$strip", '-P', (Join-Path $root 'cmake/Portable.cmake'))
    Run 'cmake' $params
    if (-not (Test-Path -LiteralPath (Join-Path $stage 'powersurge.exe') -PathType Leaf)) { throw 'Staging did not produce powersurge.exe; current build retained.' }
    if (Test-Path -LiteralPath $output) {
        foreach ($relative in $directorySnapshot.Keys) { New-Item -ItemType Directory -Path (Join-Path $stage $relative) -Force | Out-Null }
    }
    foreach ($entry in $preserve) {
        if ((Get-FileHash -LiteralPath $entry.Source -Algorithm SHA256).Hash -ne $entry.Hash) { throw "Current build changed during staging: $($entry.Relative). Both directories retained." }
        $destination = Join-Path $stage $entry.Relative
        $parent = Split-Path -Parent $destination
        New-Item -ItemType Directory -Path $parent -Force | Out-Null
        if (Test-Path -LiteralPath $destination -PathType Leaf) {
            if ((Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -ne $entry.Hash) { Write-Warning "Preserving existing build file over staged copy: $($entry.Relative)" }
        }
        Copy-Item -LiteralPath $entry.Source -Destination $destination -Force
        if ((Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -ne $entry.Hash) { throw "Preserved copy differs: $($entry.Relative). Current build retained." }
    }
    # Refuse a concurrent edit after the copy, including files added meanwhile.
    if (Test-Path -LiteralPath $output) {
        $now = @(Get-ChildItem -LiteralPath $output -Force -File -Recurse)
        if ($now.Count -ne $sourceCount) { throw 'Current build changed during staging; both directories retained.' }
        $nowDirs = @(Get-ChildItem -LiteralPath $output -Force -Directory -Recurse)
        if ($nowDirs.Count -ne $directorySnapshot.Count) { throw 'Current build directories changed during staging; both directories retained.' }
        foreach ($directory in $nowDirs) { $relative=$directory.FullName.Substring($output.Length).TrimStart('\'); if (-not $directorySnapshot.ContainsKey($relative)) { throw "Current build directory changed: $relative. Both directories retained." } }
        foreach ($file in $now) { $relative=$file.FullName.Substring($output.Length).TrimStart('\'); if (-not $snapshot.ContainsKey($relative) -or (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash -ne $snapshot[$relative]) { throw "Current build changed: $relative. Both directories retained." } }
        if (Get-Process -Name 'powersurge' -ErrorAction SilentlyContinue) { throw 'PowerSurge started during staging; both directories retained.' }
        try {
            Move-Item -LiteralPath $output -Destination $previous
        } catch {
            $reason = $_.Exception.Message
            throw "Could not move the existing build directory: $reason`nThe existing build is unchanged. The staged build is retained at: $stage`nClose PowerSurge and any terminal, editor, File Explorer window or other process using the build directory, then run Build.ps1 again. If it still fails, check folder permissions or security software. Do not manually replace the build with the staged copy: files may have changed since staging."
        }
    }
    try { Move-Item -LiteralPath $stage -Destination $output }
    catch { if ((Test-Path -LiteralPath $previous) -and -not (Test-Path -LiteralPath $output)) { Move-Item -LiteralPath $previous -Destination $output }; throw }
    if (Test-Path -LiteralPath $previous) { Write-Host "Previous build retained at $previous" }
    Write-Host "Ready: $(Join-Path $output 'powersurge.exe')"
} finally { Pop-Location; Stop-Transcript | Out-Null }
