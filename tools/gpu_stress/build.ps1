# Run after the regular WSL Windows-native build. Reuses the same build log and lock.
$ErrorActionPreference = 'Stop'
Push-Location (Resolve-Path (Join-Path $PSScriptRoot '../..'))
try {
    $out = (Resolve-Path '../windows-native-build').Path
    $lock = [IO.File]::Open((Join-Path $out '.kazarov-build.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
    try {
        python -c "import sys;sys.path.insert(0,'tools/pc-build');import build_ct_wsl as b;b.show_build_log()"
        if ($LASTEXITCODE) { throw 'Could not open build log' }
        wsl.exe -d Ubuntu-24.04 --exec bash -c 'export PATH=$HOME/ct-pre/llvm/bin:$PATH CCACHE_DIR=$HOME/ct-pre/cache/cxx CCACHE_COMPILERTYPE=clang; set -o pipefail; python3 tools/gpu_stress/build.py ../windows-native-build 2>&1 | tee -a ~/ct-pre/build.log'
        if ($LASTEXITCODE) { throw 'Stress build failed' }
    } finally { $lock.Dispose() }
} finally { Pop-Location }
