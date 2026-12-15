param(
    [switch] $Packaged,
    [switch] $ProTelemetry,
    [switch] $RallyKit,
    [switch] $StagePreview,
    [switch] $StageLab,
    [ValidateSet('venues', 'wheel_input', 'garage', 'drive', 'controller', 'reverse_drive', 'skidpad_surface', 'circuit_handling', 'rally', 'rally_ground', 'rally_brake', 'rally_balance', 'brake_turn', 'dirt_pad', 'rear_lock', 'pad_features', 'seasons', 'hill_climb', 'tire_types', 'menu', 'tire_effects', 'rally_stage')]
    [string[]] $Tests = @('venues', 'wheel_input', 'garage', 'drive', 'controller', 'reverse_drive', 'skidpad_surface', 'circuit_handling', 'rally', 'rally_ground', 'rally_brake', 'rally_balance', 'brake_turn', 'dirt_pad', 'rear_lock', 'pad_features', 'seasons', 'hill_climb', 'tire_types')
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
    if ($RallyKit -and $test -in @('venues','rally_stage')) {
        # Exercise the installed models without touching the author's local placements.
        $library = "$root\unreal\CarSim\Saved\RallyKit"
        $fixture = "$output\$name\Saved\RallyKit"
        New-Item -ItemType Directory -Path "$fixture\models" -Force | Out-Null
        Copy-Item -LiteralPath "$library\catalog.json" -Destination $fixture -ErrorAction Stop
        $catalog = Get-Content -Raw "$fixture\catalog.json" | ConvertFrom-Json
        $objectsIndex = 0
        $objects = @(foreach ($item in $catalog.assets) {
            if ($item.hash -cnotmatch '^[0-9a-f]{64}$') { throw 'Invalid model hash' }
            Copy-Item -LiteralPath "$library\models\$($item.hash).rkm" -Destination "$fixture\models"
            @{asset=$item.id;station_m=5+($objectsIndex*900/$catalog.assets.Count);offset_m=15;yaw_deg=25}
            $objectsIndex++
        })
        if (!$objects.Count) { throw 'Import RallyKit before running its venue test.' }
        if ($test -eq 'venues') {
            @{schema_version=1;library='rallykit';routes=@(@{key='maineracing.mini-rally/forest';objects=$objects})} |
                ConvertTo-Json -Depth 8 | Set-Content -Encoding utf8 "$fixture\placements.json"
        }
    }
    # HUD hit boxes and cosmetic tire effects require a renderer.
    $render = @('-nullrhi')
    if ($test -in @('menu', 'tire_effects')) {
        $render = @('-RenderOffscreen', '-windowed', '-ResX=1440', '-ResY=900')
    }
    if ($StagePreview -and $test -eq 'rally_stage') {
        $render = @('-StagePreview','-RenderOffscreen','-windowed','-ResX=1280','-ResY=720')
    }
    $options = $prefix + $render + @(
        '-unattended', '-nosplash', '-nosound',
        "-UserDir=`"$output\$name`"", "-CarTest=$test", "-CarReportPath=`"$report`""
    )
    if ($StageLab -and $test -eq 'rally_stage') { $options += '-StageLab' }
    if ($ProTelemetry) { $options += '-CarLogEveryFrame' }
    if ($name -eq 'brake_turn_lab') { $options += '-CarHillLab' }
    # Keep base tests independent of any packs installed in the user's home folder.
    if ($test -ne 'rally_stage') { $options += "-RallyStageDir=`"$output\EmptyStages`"" }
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
    if ($RallyKit -and $test -eq 'venues' -and $result.rallykit_models -ne $objects.Count) {
        throw "Expected $($objects.Count) RallyKit models. Check $report"
    }
    if ($RallyKit -and $test -eq 'rally_stage' -and !$result.rallykit_models) {
        throw "Expected stage dressing from RallyKit. Check $report"
    }
    return $result
}

foreach ($test in $Tests) {
    $result = Invoke-DrivingTest $test $test
    Write-Host "PASS $test"
    if ($test -eq 'brake_turn') {
        $lab = Invoke-DrivingTest $test brake_turn_lab
        if ($result.setup.car -ne '670 HP' -or $lab.setup.car -ne 'Lab') {
            throw 'Expected both cars in the brake turn comparison.'
        }
        Write-Host 'PASS brake_turn_lab'
    }
    if ($test -eq 'garage') {
        # Reopen the saved setup in a fresh process and drive it on the pad.
        $saved = Get-Content -Raw -LiteralPath $result.setup_test_file | ConvertFrom-Json
        $drive = Invoke-DrivingTest drive setup_reload $result.setup_test_file
        if ($drive.mass_kg -ne $saved.parameters.mass_kg -or
            $drive.setup.parameters.brake_bias_front_pct -ne $saved.parameters.brake_bias_front_pct -or
            $drive.setup.tire_type -ne $saved.tire_type -or
            $drive.setup.dirt_balance -ne $saved.dirt_balance -or
            $drive.setup.car -ne $saved.car -or
            $drive.setup.driver_aids.abs -ne $saved.driver_aids.abs) {
            throw 'Startup settings differ from the saved garage setup.'
        }
        Write-Host 'PASS setup_reload'
    }
}
