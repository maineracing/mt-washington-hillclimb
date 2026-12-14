param(
    [switch] $Packaged,
    [ValidateSet('wheel_input', 'garage', 'drive', 'controller', 'reverse_drive', 'skidpad_surface', 'hill_climb')]
    [string[]] $Tests = @('wheel_input', 'garage', 'drive', 'controller', 'reverse_drive', 'skidpad_surface', 'hill_climb')
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$project = "$root\unreal\CarSim\CarSim.uproject"
if ($Packaged) {
    # Launch the game directly so the process handle belongs to the test.
    $exe = "$root\builds\windows\CarSim\Binaries\Win64\CarSim-Win64-Shipping.exe"
    # Shipping builds ignore Unreal's -benchmark and -fps options.
    $prefix = @('-Deterministic')
} else {
    $engine = $env:UE_ENGINE_ROOT
    if (!$engine) { $engine = "$env:ProgramFiles\Epic Games\UE_5.8" }
    $exe = "$engine\Engine\Binaries\Win64\UnrealEditor.exe"
    $prefix = @("`"$project`"", '-game', '-benchmark', '-fps=60')
}
if (!(Test-Path -LiteralPath $exe -PathType Leaf)) { throw "Missing executable $exe" }

# Use fresh paths so an earlier run cannot supply a passing report or best time.
$output = "$root\builds\tests\$([guid]::NewGuid())"
New-Item -ItemType Directory -Path $output | Out-Null
Write-Host "Test reports in $output"
function Invoke-DrivingTest([string] $test, [string] $name, [string] $setupFile) {
    $report = "$output\$name.json"
    $options = $prefix + @(
        '-unattended', '-nosplash', '-nullrhi', '-nosound',
        "-UserDir=`"$output\$name`"", "-CarTest=$test", "-CarReportPath=`"$report`""
    )
    if ($setupFile) { $options += "-CarSetupFile=`"$setupFile`"" }
    $process = Start-Process -FilePath $exe -ArgumentList $options -WindowStyle Hidden -PassThru
    if (!$process.WaitForExit(1200000)) {
        $process.Kill()
        throw "Timed out running $name"
    }
    $result = $null
    if (Test-Path -LiteralPath $report) {
        $result = Get-Content -Raw -LiteralPath $report | ConvertFrom-Json
    }
    if ($process.ExitCode -ne 0 -or $result.test -ne $test -or $result.passed -ne $true) {
        throw "FAIL $name (exit $($process.ExitCode)). Check $report"
    }
    return $result
}

foreach ($test in $Tests) {
    $result = Invoke-DrivingTest $test $test
    Write-Host "PASS $test"
    if ($test -eq 'garage') {
        # Reopen the saved setup in a fresh process and drive it on the pad.
        $saved = Get-Content -Raw -LiteralPath $result.setup_test_file | ConvertFrom-Json
        $drive = Invoke-DrivingTest drive setup_reload $result.setup_test_file
        if ($drive.mass_kg -ne $saved.parameters.mass_kg -or
            $drive.setup.driver_aids.abs -ne $saved.driver_aids.abs) {
            throw 'Startup settings differ from the saved garage setup.'
        }
        Write-Host 'PASS setup_reload'
    }
}
