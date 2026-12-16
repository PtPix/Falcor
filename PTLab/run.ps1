param(
    [ValidateSet('Live', 'Uniform', 'RIS', 'Temporal', 'Spatial', 'Reference', 'ReSTIRPT', 'AreaReSTIR')]
    [string]$Preset = 'Live',
    [string]$Experiment = $env:PTLAB_EXPERIMENT,
    [string]$Scene = "$PSScriptRoot\scenes\Studio.pyscene",
    [ValidateRange(1, 16384)][int]$Width = 1280,
    [ValidateRange(1, 16384)][int]$Height = 720,
    [string]$BuildDir,
    [ValidateSet('Release', 'RelWithDebInfo', 'Debug')]
    [string]$Config = 'Release',
    [switch]$Build,
    [switch]$Compare,
    [switch]$Test
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

if ($Experiment) {
    if ([IO.Path]::GetExtension($Experiment) -ne '.json') {
        $Experiment = "$PSScriptRoot\experiments\$Experiment.json"
    } elseif (-not (Split-Path -Parent $Experiment) -and -not (Test-Path -LiteralPath $Experiment)) {
        $Experiment = "$PSScriptRoot\experiments\$Experiment"
    }
    $Experiment = (Resolve-Path -LiteralPath $Experiment).Path
}

if (-not $BuildDir) {
    $candidates = @(
        "$root\cmake-build-$Config"
        "$root\build\windows-vs2022"
        "$root\build\windows-ninja-msvc"
    )
    if (-not $PSBoundParameters.ContainsKey('Config')) { $candidates += "$root\cmake-build-debug" }
    $BuildDir = $candidates | Where-Object { Test-Path -LiteralPath "$_\CMakeCache.txt" } | Select-Object -First 1
}
if (-not $BuildDir -or -not (Test-Path -LiteralPath "$BuildDir\CMakeCache.txt")) {
    throw 'Run setup_vs2022.bat from the Falcor root first, or pass -BuildDir with a configured CMake directory.'
}
$BuildDir = (Resolve-Path -LiteralPath $BuildDir).Path
$cache = Get-Content -LiteralPath "$BuildDir\CMakeCache.txt"
$bin = "$BuildDir\bin"
if ($cache -match '^CMAKE_CONFIGURATION_TYPES:') {
    $bin += "\$Config"
} else {
    $singleConfig = ($cache -match '^CMAKE_BUILD_TYPE:STRING=') -replace '^CMAKE_BUILD_TYPE:STRING=', ''
    if ($PSBoundParameters.ContainsKey('Config') -and $Config -ne $singleConfig) {
        throw "This build directory is configured for $singleConfig. Use -BuildDir to select a $Config build."
    }
    $Config = $singleConfig
}
$mogwai = "$bin\Mogwai.exe"
$plugin = "$bin\plugins\PTLab.dll"

if (-not [IO.Path]::IsPathRooted($Scene) -and -not (Test-Path -LiteralPath $Scene)) {
    $Scene = "$root\media\$Scene"
}
$Scene = (Resolve-Path -LiteralPath $Scene).Path

if ($Build -or -not (Test-Path -LiteralPath $mogwai) -or -not (Test-Path -LiteralPath $plugin)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $vcvars = "$vs\VC\Auxiliary\Build\vcvars64.bat"
    if (-not (Test-Path -LiteralPath $vcvars)) { throw 'Install Visual Studio C++ x64 build tools.' }
    $cmake = ($cache -match '^CMAKE_COMMAND:INTERNAL=') -replace '^CMAKE_COMMAND:INTERNAL=', ''
    Push-Location -LiteralPath $BuildDir
    try {
        & $env:ComSpec /d /c "call `"$vcvars`" && `"$cmake`" --build . --config $Config --target Mogwai --parallel 6"
        if ($LASTEXITCODE -ne 0) { throw 'Mogwai build failed.' }
    } finally {
        Pop-Location
    }
    if (-not (Test-Path -LiteralPath $plugin)) { throw "Missing plugin after build: $plugin" }
}

# Keep Falcor's environment and working directory local to the child process.
$scriptPath = "$PSScriptRoot\Lab.py"
if ($Test) {
    $scriptPath = "$PSScriptRoot\tests\smoke.py"
    $Width = 320
    $Height = 180
}
$start = New-Object System.Diagnostics.ProcessStartInfo
$start.FileName = $mogwai
$start.WorkingDirectory = $root
$start.UseShellExecute = $false
$start.CreateNoWindow = -not $Test
$start.EnvironmentVariables['FALCOR_DEVMODE'] = '1'
$start.EnvironmentVariables['PTLAB_SCENE'] = $Scene
$start.EnvironmentVariables['PTLAB_PRESET'] = $Preset
$start.EnvironmentVariables['PTLAB_EXPERIMENT'] = $Experiment
$start.EnvironmentVariables['PTLAB_COMPARE'] = [string][int]$Compare.IsPresent
$start.Arguments = "--script `"$scriptPath`" --width $Width --height $Height"
if ($Test) {
    $label = if ($Experiment) { 'Experiment-' + [IO.Path]::GetFileNameWithoutExtension($Experiment) } else { $Preset }
    $outputDir = "$root\build\ptlab\$label"
    New-Item -ItemType Directory -Force -Path $outputDir | Out-Null
    $start.EnvironmentVariables['PTLAB_OUTPUT'] = $outputDir
    $start.EnvironmentVariables['PTLAB_EXPERIMENT_DIR'] = "$outputDir\presets"
    $start.Arguments += " --headless --logfile `"$outputDir\Mogwai.log`""
    $started = Get-Date
}

$process = [System.Diagnostics.Process]::Start($start)
if ($Test) {
    $process.WaitForExit()
    if ($process.ExitCode -ne 0) { throw "Mogwai failed. See $outputDir\Mogwai.log" }
    $studio = $Scene -eq "$PSScriptRoot\scenes\Studio.pyscene"
    $checkHistory = $studio -and -not $Experiment -and $Preset -eq 'Live'
    & "$PSScriptRoot\tests\verify.ps1" -Dir $outputDir -Started $started -CheckHistory $checkHistory -Compare:$Compare
    Write-Host "PTLab $label passed. Captures in $outputDir"
}
