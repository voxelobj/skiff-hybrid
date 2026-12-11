# SPDX-License-Identifier: GPL-3.0-only
param([switch]$Baseline, [string]$OutputDirectory)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
Set-Location -LiteralPath $projectRoot
$env:PYTHONUTF8 = '1'
$env:PATH = (Join-Path $projectRoot '.tools/raqm') + ';' + $env:PATH
if (-not $env:JIELI_TOOLCHAIN) { $env:JIELI_TOOLCHAIN = Join-Path $projectRoot '.tools/jieli-win/C$/JL' }
if (-not $env:AC79_SDK) { $env:AC79_SDK = Join-Path $projectRoot '.tools/ac79' }
if (-not $OutputDirectory) { $OutputDirectory = if ($Baseline) { 'build/native-baseline' } else { 'build/native' } }
$env:FELUCCA_BUILD_DIR = Join-Path $projectRoot $OutputDirectory
$env:FELUCCA_SAMPLER = $(if ($Baseline) { '0' } else { '1' })
$buildLog = Join-Path $projectRoot $(if ($Baseline) { 'build/baseline-build.log' } else { 'build/native-build.log' })
New-Item -ItemType Directory -Force (Join-Path $projectRoot 'build') | Out-Null
& .tools/venv/Scripts/python.exe tools/build.py 2>&1 | Tee-Object -FilePath $buildLog
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& .tools/venv/Scripts/python.exe tests/target_budget.py (Join-Path $env:FELUCCA_BUILD_DIR 'felucca.dis') |
    Tee-Object -FilePath (Join-Path $env:FELUCCA_BUILD_DIR 'target-budget.log')
exit $LASTEXITCODE
