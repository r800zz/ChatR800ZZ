param([Parameter(Mandatory)][ValidateSet('cpu','cuda','vulkan')][string]$Backend)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$tag = 'b13548'
$release = "https://github.com/ggml-org/llama.cpp/releases/download/$tag"
$cache = Join-Path $PSScriptRoot "build\llama-downloads\$tag"
$runtimeRoot = Join-Path $PSScriptRoot 'build\Release\llama'
$requiredFiles = @('llama-server.exe','ggml-base.dll')
switch ($Backend) {
    'cpu' {
        $packages = [ordered]@{
            "llama-$tag-bin-win-cpu-x64.zip" = '1513a0fd44d607b42828b6499f56ff6b3c7a94bd91770e8305c90d408f44cbc6'
        }
    }
    'cuda' {
        $packages = [ordered]@{
            "llama-$tag-bin-win-cuda-13.5-x64.zip" = '0bc52f4991ce136b0b35517f44e89a2bc26b4b6c8d5af49a5cd268502d5a5da2'
            'cudart-llama-bin-win-cuda-13.5-x64.zip' = 'c2bf4cc202bfbaaa7a0b75f5082457c3811326947bb216059b72839d844e9cba'
        }
        $requiredFiles += @('ggml-cuda.dll','cudart64_13.dll','cublas64_13.dll','cublasLt64_13.dll')
    }
    'vulkan' {
        $packages = [ordered]@{
            "llama-$tag-bin-win-vulkan-x64.zip" = '3e5fec8ec11e2c36b947a69a4e443574d91bb9da910ba578bf1507acea278827'
        }
        $requiredFiles += 'ggml-vulkan.dll'
    }
}

function Get-ReleaseArchive([string]$Name, [string]$Hash) {
    $archive = Join-Path $cache $Name
    if (!(Test-Path -LiteralPath $archive -PathType Leaf)) {
        $part = "$archive.part"
        & curl.exe --fail --location --silent --show-error --retry 3 --connect-timeout 30 --speed-limit 1024 --speed-time 90 --output $part "$release/$Name"
        if ($LASTEXITCODE -ne 0) { throw "Cannot download $Name" }
        if ((Get-FileHash -LiteralPath $part -Algorithm SHA256).Hash -ne $Hash) {
            throw "Checksum mismatch: $part"
        }
        Move-Item -LiteralPath $part -Destination $archive
    }
    if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash -ne $Hash) {
        throw "Checksum mismatch: $archive"
    }
    return $archive
}

New-Item -ItemType Directory -Path $cache, $runtimeRoot -Force | Out-Null
$runtimeRoot = (Resolve-Path -LiteralPath $runtimeRoot).ProviderPath
$destination = Join-Path $runtimeRoot $Backend
$stage = Join-Path $runtimeRoot ('.llama-staged-' + [guid]::NewGuid().ToString('N'))
$previous = Join-Path $runtimeRoot ('.llama-previous-' + [guid]::NewGuid().ToString('N'))

# Swap entire directories to avoid mixing ggml DLLs from different releases.
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    foreach ($package in $packages.GetEnumerator()) {
        $archive = Get-ReleaseArchive $package.Key $package.Value
        $zip = [IO.Compression.ZipFile]::OpenRead($archive)
        try {
            foreach ($entry in $zip.Entries) {
                if ($entry.Name -ne $entry.FullName) { continue }
                if ($entry.Name -eq 'llama-server.exe' -or
                    $entry.Name -match '^(ggml(?:-.*)?|libomp|llama|llama-common|llama-server-impl|mtmd|cublas64_13|cublasLt64_13|cudart64_13)\.dll$' -or
                    $entry.Name -match '^(LICENSE|NOTICE|EULA|COPYING)') {
                    [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, (Join-Path $stage $entry.Name), $true)
                }
            }
        } finally { $zip.Dispose() }
    }
    $server = Join-Path $stage 'llama-server.exe'
    foreach ($name in $requiredFiles) {
        if (!(Test-Path -LiteralPath (Join-Path $stage $name) -PathType Leaf)) { throw "llama.cpp $Backend release is missing $name" }
    }
    if (!(Get-ChildItem -LiteralPath $stage -Filter 'ggml-cpu*.dll' -File | Select-Object -First 1)) {
        throw "llama.cpp $Backend release is missing a CPU backend DLL"
    }
    $info = New-Object System.Diagnostics.ProcessStartInfo($server, '--version')
    $info.UseShellExecute = $false
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $info.CreateNoWindow = $true
    $process = [Diagnostics.Process]::Start($info)
    try {
        $version = $process.StandardOutput.ReadToEnd() + $process.StandardError.ReadToEnd()
        $process.WaitForExit()
        if ($process.ExitCode -ne 0 -or $version -notmatch '\b13548\b') { throw "Unexpected llama.cpp $Backend runtime version: $version" }
    } finally { $process.Dispose() }

    foreach ($path in @($stage,$destination,$previous)) {
        if ((Split-Path -Parent ([IO.Path]::GetFullPath($path))) -ne $runtimeRoot) {
            throw "Unexpected llama.cpp deployment path: $path"
        }
        if ((Test-Path -LiteralPath $path) -and
            ((Get-Item -LiteralPath $path -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Refusing to move a linked runtime directory: $path"
        }
    }
    if (Test-Path -LiteralPath $destination) { [IO.Directory]::Move($destination,$previous) }
    try {
        [IO.Directory]::Move($stage,$destination)
    } catch {
        if (Test-Path -LiteralPath $previous) { [IO.Directory]::Move($previous,$destination) }
        throw
    }
    $licenses = Join-Path $PSScriptRoot 'build\Release\licenses\llama.cpp'
    New-Item -ItemType Directory -Path $licenses -Force | Out-Null
    $provenance = @("https://github.com/ggml-org/llama.cpp/releases/tag/$tag", $version.Trim())
    $provenance += $packages.GetEnumerator() | ForEach-Object { "$($_.Key) SHA256: $($_.Value)" }
    Set-Content -LiteralPath (Join-Path $licenses "source-version-$Backend.txt") -Encoding UTF8 -Value $provenance
    Get-ChildItem -LiteralPath $destination -File | Where-Object { $_.Name -match '^(LICENSE|NOTICE|EULA|COPYING)' } |
        ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $licenses "release-$Backend-$($_.Name)") -Force }
    Write-Host "Deployed llama.cpp $Backend $tag to $destination"
} finally {
    foreach ($path in @($stage,$previous)) {
        if (Test-Path -LiteralPath $path -PathType Container) {
            $resolved = (Resolve-Path -LiteralPath $path).ProviderPath
            if ((Split-Path -Parent $resolved) -eq $runtimeRoot -and
                (Split-Path -Leaf $resolved) -match '^\.llama-(staged|previous)-[0-9a-f]{32}$' -and
                !((Get-Item -LiteralPath $resolved -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) {
                # Preserve a previous runtime if rollback could not restore it.
                if ($path -eq $previous -and !(Test-Path -LiteralPath $destination -PathType Container)) { continue }
                Remove-Item -LiteralPath $resolved -Recurse -Force
            }
        }
    }
}
