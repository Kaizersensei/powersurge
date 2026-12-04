# Rebuild the one test-ready PowerSurge installation. Signed: President.
# This intentionally removes everything in build/, including project data and saves.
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
    if (Test-Path -LiteralPath $output) {
        $item = Get-Item -LiteralPath $output -Force
        if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'build is not an ordinary directory; refusing to remove it.' }
        $actual = [IO.Path]::GetFullPath($item.FullName).TrimEnd([IO.Path]::DirectorySeparatorChar)
        if (-not [string]::Equals($actual, $expected, [StringComparison]::OrdinalIgnoreCase)) { throw 'Resolved build directory is not the expected target.' }
        $links = Get-ChildItem -LiteralPath $actual -Force -Recurse | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint } | Select-Object -First 1
        if ($links) { throw "build contains a link ($($links.FullName)); refusing recursive removal." }
        $running = Get-Process -Name 'powersurge' -ErrorAction SilentlyContinue | Where-Object { try { [string]::Equals($_.Path, (Join-Path $output 'powersurge.exe'), [StringComparison]::OrdinalIgnoreCase) } catch { $false } }
        if ($running) { throw 'Close the running game from build before rebuilding.' }
        Write-Host 'Removing build/ and everything it contains, including project data and saves...'
        Remove-Item -LiteralPath $actual -Recurse -Force
    }
    Write-Host 'Staging fresh runtime and assets...'
    $params = @("-DPS_EXE=$exe", "-DPS_SOURCE=$root", "-DPS_OUTPUT=$output", "-DPS_DLLDIR=$(Split-Path -Parent $compiler)", "-DPS_OBJDUMP=$objdump", "-DPS_STRIP=$strip", '-P', (Join-Path $root 'cmake/Portable.cmake'))
    Run 'cmake' $params
    if (-not (Test-Path -LiteralPath (Join-Path $output 'powersurge.exe') -PathType Leaf)) { throw 'Staging did not produce powersurge.exe.' }
    Write-Host "Ready: $(Join-Path $output 'powersurge.exe')"
} finally { Pop-Location; Stop-Transcript | Out-Null }
