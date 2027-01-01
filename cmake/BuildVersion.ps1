# PowerSurge build version fingerprinting. Signed: President.
function Get-PowerSurgeSourceFingerprint([string] $Root) {
    $rootPath = [IO.Path]::GetFullPath($Root).TrimEnd('\','/')
    $extensions = @('.c','.cc','.cpp','.cxx','.cppm','.m','.mm','.s','.asm','.h','.hh','.hpp','.hxx','.inc','.in','.rc','.ico','.cmake','.ss','.glsl','.vert','.frag','.hlsl','.ps1','.sh','.bat')
    $files = [Collections.Generic.List[string]]::new()
    foreach ($relative in @('src','bsl','cmake','assets/game')) {
        $directory = Join-Path $rootPath $relative
        if (-not (Test-Path -LiteralPath $directory -PathType Container)) { continue }
        foreach ($file in Get-ChildItem -LiteralPath $directory -Recurse -File) {
            $name = $file.Name
            if ($extensions -notcontains $file.Extension.ToLowerInvariant() -and $name -ne 'CMakeLists.txt') { continue }
            $path = [IO.Path]::GetFullPath($file.FullName)
            if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Linked source file is not supported: $path" }
            $files.Add($path.Substring($rootPath.Length + 1).Replace('\','/'))
        }
    }
    foreach ($relative in @('CMakeLists.txt','CMakePresets.json','cmake/Toolchain.lock.json','Build.ps1')) {
        if (Test-Path -LiteralPath (Join-Path $rootPath $relative) -PathType Leaf) { $files.Add($relative) }
    }
    $files.Sort([StringComparer]::Ordinal)
    $sha = [Security.Cryptography.SHA256]::Create()
    $manifest = [IO.MemoryStream]::new()
    try {
        foreach ($relative in $files) {
            $full = Join-Path $rootPath ($relative.Replace('/',[IO.Path]::DirectorySeparatorChar))
            if ($relative -eq 'src/core/powersurge_version.h') {
                $header = [IO.File]::ReadAllText($full)
                $header = [regex]::Replace($header,'(?m)^(#define POWERSURGE_VERSION_(?:MAJOR|MINOR|PATCH|SERIAL|PRERELEASE)\s+)[0-9]+','${1}<VERSION>')
                $header = [regex]::Replace($header,'(?m)^(#define POWERSURGE_VERSION_STAGE\s+)"[abc]"','${1}<STAGE>')
                $digest = $sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($header))
            } else {
                $stream = [IO.File]::Open($full,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
                try { $digest = $sha.ComputeHash($stream) } finally { $stream.Dispose() }
            }
            $name = [Text.Encoding]::UTF8.GetBytes($relative)
            $length = [BitConverter]::GetBytes([int]$name.Length)
            if (-not [BitConverter]::IsLittleEndian) { [Array]::Reverse($length) }
            $manifest.Write($length,0,$length.Length); $manifest.Write($name,0,$name.Length); $manifest.Write($digest,0,$digest.Length)
        }
        $manifest.Position = 0
        return ([BitConverter]::ToString($sha.ComputeHash($manifest))).Replace('-','').ToLowerInvariant()
    } finally { $manifest.Dispose(); $sha.Dispose() }
}
function Get-PowerSurgeVersion([string] $Header) {
    $values = @{}
    foreach ($name in @('MAJOR','MINOR','PATCH','SERIAL','PRERELEASE')) {
        $matches = [regex]::Matches($Header,"(?m)^#define POWERSURGE_VERSION_$name ([0-9]+)\s*\r?$")
        if ($matches.Count -ne 1) { throw "Invalid PowerSurge version field: $name" }
        $values[$name] = [int]::Parse($matches[0].Groups[1].Value,[Globalization.CultureInfo]::InvariantCulture)
    }
    $stage = [regex]::Matches($Header,'(?m)^#define POWERSURGE_VERSION_STAGE "([abc])"\s*\r?$')
    if ($stage.Count -ne 1 -or $values.PRERELEASE -notin @(0,1) -or ($values.PRERELEASE -eq 1 -and $values.SERIAL -lt 1)) { throw 'Invalid PowerSurge version stage or serial.' }
    $values.STAGE = $stage[0].Groups[1].Value
    $values.STRING = "$($values.MAJOR).$($values.MINOR).$($values.PATCH)"
    if ($values.PRERELEASE -eq 1) { $values.STRING += "-$($values.STAGE)$($values.SERIAL)" }
    return $values
}
function Set-PowerSurgeVersionSerial([string] $Header, [int] $Serial) {
    if ($Serial -lt 1) { throw 'Prerelease serial must be positive.' }
    $pattern = '(?m)^(#define POWERSURGE_VERSION_SERIAL )[0-9]+(\r?)$'
    if ([regex]::Matches($Header,$pattern).Count -ne 1) { throw 'Invalid PowerSurge version serial.' }
    return [regex]::Replace($Header,$pattern,('${1}' + $Serial.ToString([Globalization.CultureInfo]::InvariantCulture) + '${2}'))
}
function Select-PowerSurgeVersion($Version,[string] $Fingerprint,$Previous,[bool] $HasInstalledBuild) {
    $same = $Previous -and $Previous.source_fingerprint -eq $Fingerprint
    $sameVersion = $Previous -and $Previous.version -eq $Version.STRING
    if ($Previous -and $same) { return @{ serial=$Version.SERIAL; reason='unchanged source'; increment=$false } }
    if ($Previous -and -not $sameVersion) { return @{ serial=$Version.SERIAL; reason='explicit version change'; increment=$false } }
    if (-not $Previous -and -not $HasInstalledBuild) { return @{ serial=$Version.SERIAL; reason='first recorded build'; increment=$false } }
    if ($Version.PRERELEASE -eq 0) { throw 'Code changed since the approved release. Select the next prerelease version before building.' }
    if ($Version.SERIAL -ge [int]::MaxValue) { throw 'Prerelease serial is exhausted.' }
    return @{ serial=($Version.SERIAL + 1); reason= $(if ($Previous -and $Previous.source_fingerprint) { 'code changed' } else { 'previous source fingerprint unavailable' }); increment=$true }
}

function Write-PowerSurgeFileAtomically([string] $Path, [byte[]] $Bytes) {
    $token = [guid]::NewGuid().ToString('N')
    $temporary = $Path + '.build-' + $token + '.tmp'
    $backup = $Path + '.build-' + $token + '.bak'
    $replaced = $false
    try {
        [IO.File]::WriteAllBytes($temporary,$Bytes)
        [IO.File]::Replace($temporary,$Path,$backup)
        $replaced = $true
    } finally {
        if (Test-Path -LiteralPath $temporary -PathType Leaf) { try { [IO.File]::Delete($temporary) } catch { Write-Warning 'Could not remove a temporary version file.' } }
        if ($replaced -and (Test-Path -LiteralPath $backup -PathType Leaf)) { try { [IO.File]::Delete($backup) } catch { Write-Warning 'Could not remove a version backup file.' } }
    }
}
