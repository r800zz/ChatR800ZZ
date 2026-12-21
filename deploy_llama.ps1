# 20261129 - Deploy the separately built llama.cpp runtime and license notices.
param([switch]$CpuOnly)
$ErrorActionPreference = 'Stop'

function Copy-LlamaRuntime([string]$Source, [string]$Destination, [string]$BackendDll) {
    foreach ($name in @('llama-server.exe', $BackendDll)) {
        if (!(Test-Path -LiteralPath (Join-Path $Source $name) -PathType Leaf)) {
            throw "Missing llama.cpp runtime: $name in $Source"
        }
    }
    New-Item -ItemType Directory -Path $Destination -Force | Out-Null
    Get-ChildItem -LiteralPath $Source -File | Where-Object { $_.Extension -eq '.dll' -or $_.Name -eq 'llama-server.exe' } | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $Destination -Force
    }
    Write-Host "Deployed llama.cpp runtime to $Destination"
}

try {
    $root = $PSScriptRoot
    $src = Join-Path $root 'build\llama-ov\bin\Release'
    $dest = Join-Path $root 'build\Release\llama'
    Copy-LlamaRuntime (Join-Path $root 'build\llama-cpu\bin\Release') (Join-Path $dest 'cpu') 'ggml-cpu.dll'
    if ($CpuOnly) { exit 0 }
    Copy-LlamaRuntime $src $dest 'ggml-openvino.dll'
    # vcpkg may provide the OpenCL loader instead of the system graphics driver.
    if ($env:VCPKG_ROOT) {
        $ocl = Join-Path $env:VCPKG_ROOT 'installed\x64-windows\bin\OpenCL.dll'
        if (Test-Path -LiteralPath $ocl) { Copy-Item -LiteralPath $ocl -Destination $dest -Force }
    }
    # 20261129 - Deploy independent CUDA/Vulkan runtimes; never mix ggml DLLs.
    foreach ($family in @('cuda','vulkan')) {
        $gpuSrc = Join-Path $root "build\llama-$family\bin\Release"
        $gpuDest = Join-Path $dest $family
        if (!(Test-Path -LiteralPath (Join-Path $gpuSrc 'llama-server.exe'))) {
            Write-Warning "$family runtime not built; skipping deployment"
            continue
        }
        Copy-LlamaRuntime $gpuSrc $gpuDest "ggml-$family.dll"
        if ($family -eq 'cuda') {
            if (!$env:CUDA_PATH) { throw 'CUDA_PATH required to deploy CUDA runtime DLLs' }
            $cudaBin = Join-Path $env:CUDA_PATH 'bin'
            foreach ($pattern in @('cudart64_*.dll','cublas64_*.dll','cublasLt64_*.dll')) {
                $dlls = @(Get-ChildItem -LiteralPath $cudaBin -File -Filter $pattern)
                if (!$dlls.Count) { throw "Missing CUDA redistributable: $pattern" }
                $dlls | ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $gpuDest -Force }
            }
        }
        Write-Host "Deployed llama/$family"
    }
    $repo = Join-Path $root 'third_party\llama.cpp'
    $licenses = Join-Path $root 'build\Release\licenses\llama.cpp'
    New-Item -ItemType Directory -Path $licenses -Force | Out-Null
    Get-ChildItem -LiteralPath $repo -Recurse -File | Where-Object { $_.Name -match '^(LICENSE|NOTICE|COPYING)' -and $_.FullName -notmatch '\\.git\\' } | ForEach-Object {
        $target = Join-Path $licenses $_.FullName.Substring($repo.Length).TrimStart('\')
        New-Item -ItemType Directory -Path (Split-Path -Parent $target) -Force | Out-Null
        Copy-Item -LiteralPath $_.FullName -Destination $target -Force
    }
    if ($env:VCPKG_ROOT) {
        foreach ($package in @('opencl','opencl-headers','opencl-icd-loader')) {
            $copyright = Join-Path $env:VCPKG_ROOT ("installed\x64-windows\share\$package\copyright")
            if (Test-Path -LiteralPath $copyright) { Copy-Item -LiteralPath $copyright -Destination (Join-Path $licenses "$package-copyright.txt") -Force }
        }
    }
    if ($env:CUDA_PATH) {
        Get-ChildItem -LiteralPath $env:CUDA_PATH -File | Where-Object { $_.Name -match '^(EULA|LICENSE|NOTICE)' } | ForEach-Object {
            Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $licenses ('CUDA-'+$_.Name)) -Force
        }
    }
    $commit = & git -C $repo rev-parse HEAD
    if ($LASTEXITCODE -ne 0) { throw 'Cannot record llama.cpp commit' }
    Set-Content -LiteralPath (Join-Path $licenses 'source-version.txt') -Value "https://github.com/ggml-org/llama.cpp`r`n$commit" -Encoding UTF8
    exit 0
} catch { [Console]::Error.WriteLine($_.Exception.Message); exit 1 }
