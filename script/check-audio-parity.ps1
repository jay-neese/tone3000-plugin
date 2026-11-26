# Fail if the fork changes the upstream audio engine, driver integration or
# build configuration. UI assistant changes are deliberately outside this set.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$repoPath = Split-Path $PSScriptRoot -Parent
Push-Location $repoPath
try {
    $baseline = '659d168b804494efc7b6b3fbed7348783f8ef28f'
    $protectedPaths = @('CMakeLists.txt', 'cmake', 'plugin/CMakeLists.txt',
        'plugin/src', 'plugin/include', 'plugin/ui/backend',
        'plugin/NeuralAmpModelerCore', 'plugin/AudioDSPTools', 'test', 'VERSION')
    & git diff --exit-code --ignore-submodules=none $baseline -- @protectedPaths
    if ($LASTEXITCODE -ne 0) { throw 'Audio/build sources differ from the upstream baseline.' }
    $submodules = @(& git submodule status --recursive)
    if ($LASTEXITCODE -ne 0) { throw 'Could not inspect audio dependencies.' }
    if ($submodules | Where-Object { $_ -match '^[+\-U]' }) {
        throw 'An audio dependency is missing or differs from its pinned revision.'
    }
    & git submodule foreach --quiet --recursive 'git diff --exit-code HEAD -- .'
    if ($LASTEXITCODE -ne 0) { throw 'An audio dependency has local changes.' }
    Write-Output "PASS: original audio/build sources and pinned dependencies match $baseline."
} finally {
    Pop-Location
}
