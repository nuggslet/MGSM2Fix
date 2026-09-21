[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string[]] $BuildDirectory,
    [string] $CMakePath = 'cmake.exe',
    [ValidateSet('Release', 'Debug')]
    [string] $Configuration = 'Release'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repo = Split-Path -Parent $PSScriptRoot
$source = Join-Path $repo 'tools\ketchup-deps'
$cmake = (Get-Command $CMakePath -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
$ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
if (-not (Test-Path -LiteralPath $ctest -PathType Leaf)) {
    throw "Cannot find CTest beside CMake: $ctest"
}
$expected = @(
    (Get-ChildItem -LiteralPath $PSScriptRoot -Filter 'test_ketchup*.cpp' -File).BaseName
    'test_ram_patch'
    'test_sq_dispatch_gate'
) | Sort-Object -Unique
$filter = '^test_(ketchup_.*|ram_patch|sq_dispatch_gate)$'
$directories = @(
    foreach ($path in $BuildDirectory) {
        $directory = (Resolve-Path -LiteralPath $path).ProviderPath
        $cache = Get-Content -LiteralPath (Join-Path $directory 'CMakeCache.txt')
        if ($cache -notcontains 'KETCHUP_BUILD_CHECKS:BOOL=ON') {
            throw "Configure KETCHUP_BUILD_CHECKS=ON before running checks: $directory"
        }
        $homeEntry = @($cache | Where-Object { $_.StartsWith('CMAKE_HOME_DIRECTORY:INTERNAL=') })
        if ($homeEntry.Count -ne 1) {
            throw "Cannot identify the CMake source directory: $directory"
        }
        $configuredSource = [IO.Path]::GetFullPath($homeEntry[0].Substring($homeEntry[0].IndexOf('=') + 1).Replace('/', '\'))
        if ($configuredSource -ine $source) {
            throw "Build directory does not belong to this checkout's Ketchup checks: $directory"
        }
        $directory
    }
)
$directories = @($directories | Select-Object -Unique)
if ($directories.Count -eq 0) {
    throw 'Select at least one configured build directory.'
}

foreach ($directory in $directories) {
    Write-Host "Building data-free Ketchup checks: $directory ($Configuration)"
    & $cmake --build $directory --config $Configuration --target $expected --parallel 2
    if ($LASTEXITCODE -ne 0) {
        throw "Ketchup check build failed with exit code ${LASTEXITCODE}: $directory"
    }
    $listing = & $ctest --test-dir $directory -C $Configuration -R $filter --show-only=json-v1
    if ($LASTEXITCODE -ne 0) {
        throw "CTest discovery failed with exit code ${LASTEXITCODE}: $directory"
    }
    $registered = @((($listing -join "`n") | ConvertFrom-Json).tests | ForEach-Object { $_.name }) | Sort-Object
    $difference = @(Compare-Object -ReferenceObject $expected -DifferenceObject $registered)
    if ($difference.Count -ne 0) {
        throw "Missing or unexpected CTest coverage: $($difference | Out-String)"
    }
    & $ctest --test-dir $directory -C $Configuration -R $filter --output-on-failure
    if ($LASTEXITCODE -ne 0) {
        throw "Ketchup checks failed with exit code ${LASTEXITCODE}: $directory"
    }
    Write-Host "Passed $($expected.Count) data-free checks: $directory"
}

Write-Host 'Offline checks passed. Native loading, visible effects and gameplay still require the manual acceptance plan.'
