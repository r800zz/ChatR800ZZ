# 20261128 - Copy release runtime and SDK dependencies next to the application.
param([Parameter(Mandatory=$true)][string]$Sdk,
      [Parameter(Mandatory=$true)][string]$Destination)
$ErrorActionPreference = 'Stop'
try {
    $root = (Resolve-Path -LiteralPath $Sdk).Path.TrimEnd('\')
    $dest = (Resolve-Path -LiteralPath $Destination).Path
    $dirs = @("$root\runtime\bin\intel64\Release", "$root\bin\intel64\Release")
    $dirs += @($env:OPENVINO_LIB_PATHS -split ';' | Where-Object { $_ -and $_.StartsWith($root+'\',[StringComparison]::OrdinalIgnoreCase) -and $_ -notmatch '\\(Debug|x86|Win32)(\\|$)' })
    $files = @{}
    foreach ($dir in ($dirs | Select-Object -Unique)) {
        if (!(Test-Path -LiteralPath $dir -PathType Container)) { continue }
        foreach ($file in (Get-ChildItem -LiteralPath $dir -File | Where-Object { $_.Extension -eq '.dll' -or $_.Name -eq 'plugins.xml' })) {
            if ($file.Name -match '(_debug|d_debug)\.dll$') { continue }
            if (!$files.ContainsKey($file.Name)) { $files[$file.Name] = $file.FullName }
        }
    }
    foreach ($name in @('openvino.dll','openvino_genai.dll','openvino_tokenizers.dll','openvino_intel_npu_plugin.dll','openvino_intel_cpu_plugin.dll')) {
        if (!$files.ContainsKey($name)) { throw "Required SDK DLL not found: $name" }
    }
    foreach ($name in ($files.Keys | Sort-Object)) {
        Copy-Item -LiteralPath $files[$name] -Destination (Join-Path $dest $name) -Force
        Write-Host "Copied $name"
    }
    # Preserve SDK license files and third-party notices with relative paths.
    $licenseRoot = Join-Path $dest 'licenses'
    foreach ($file in (Get-ChildItem -LiteralPath $root -Recurse -File | Where-Object { $_.Name -match '^(LICENSE|NOTICE|COPYING|THIRD.PARTY)|(?:^|[_-])third-party-programs\.txt$|^(TBB-LICENSE|Apache_license\.txt|EULA\.txt|redist\.txt)$' })) {
        $relative = $file.FullName.Substring($root.Length).TrimStart('\')
        $target = Join-Path $licenseRoot $relative
        New-Item -ItemType Directory -Path (Split-Path -Parent $target) -Force | Out-Null
        Copy-Item -LiteralPath $file.FullName -Destination $target -Force
    }
    Write-Host "Local runtime: $($files.Count) files copied to $dest"
    exit 0
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}
