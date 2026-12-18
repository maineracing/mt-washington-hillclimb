param(
    [switch] $Packaged,
    [string] $PackageDir,
    [switch] $ProTelemetry,
    [switch] $RallyKit,
    [switch] $StagePreview,
    [switch] $StageLab,
    [ValidateSet('hud_cache', 'telemetry_review', 'note_sweep', 'car_selection', 'surfaces', 'surfacepower', 'surfaceturn', 'surfacecross', 'venues', 'wheel_input', 'garage', 'drive', 'controller', 'reverse_drive', 'skidpad_surface', 'circuit_handling', 'rally', 'rally_ground', 'rally_brake', 'rally_balance', 'brake_turn', 'snow_handbrake', 'dirt_pad', 'rear_lock', 'pad_features', 'seasons', 'hill_climb', 'tire_types', 'menu', 'tire_effects', 'rally_stage', 'physics', 'grip_front', 'grip_rear', 'grip_brake', 'grip_loose', 'hill_gravel_audio', 'hill_sound')]
    [string[]] $Tests = @('venues', 'wheel_input', 'garage', 'drive', 'controller', 'reverse_drive', 'skidpad_surface', 'circuit_handling', 'rally', 'rally_ground', 'rally_brake', 'rally_balance', 'brake_turn', 'snow_handbrake', 'dirt_pad', 'rear_lock', 'pad_features', 'seasons', 'hill_climb', 'tire_types')
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$project = "$root\unreal\CarSim\CarSim.uproject"
if ($PackageDir) { $Packaged = $true }
if ($Packaged) {
    # Launch the game directly so the process handle belongs to the test.
    if (!$PackageDir) { $PackageDir = "$root\builds\windows" }
    $exe = (Resolve-Path -LiteralPath "$PackageDir\CarSim\Binaries\Win64\CarSim-Win64-Shipping.exe").Path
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
function Invoke-DrivingTest([string] $test, [string] $name, [string] $setupFile, [string[]] $extra) {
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
    if ($test -eq 'note_sweep') {
        $fixture = "$output\$name\Saved\Tests"
        New-Item -ItemType Directory -Path $fixture -Force | Out-Null
        $writer = [System.IO.BinaryWriter]::new([System.IO.File]::Create("$fixture\sound.bin"))
        try {
            foreach ($frame in 0..119) {
                foreach ($value in @( (1500 + 60*$frame), 0.6, 0.8, 8050, 9500 )) {
                    $writer.Write([single]$value)
                }
            }
        } finally { $writer.Dispose() }
        $extra += '-NoteSweep'
    }
    # HUD hit boxes and cosmetic tire effects require a renderer.
    $render = @('-nullrhi')
    if ($test -in @('menu', 'tire_effects')) {
        $render = @('-RenderOffscreen', '-windowed', '-ResX=1440', '-ResY=900')
    }
    if ($StagePreview -and $test -eq 'rally_stage') {
        $render = @('-StagePreview','-RenderOffscreen','-windowed','-ResX=1280','-ResY=720')
    }
    $clock = $prefix
    $sound = @('-nosound')
    $audioMetric = @{
        grip_front='tire_rms'; grip_rear='tire_rms'; grip_brake='lock_brake_rms'
        grip_loose='gravel_slide_rms'; hill_gravel_audio='gravel_difference_rms'; hill_sound='mix_rms'
    }[$test]
    if ($audioMetric) {
        # Shipping ignores editor console commands. Apply mixer settings only to this test profile.
        $config = New-Item -ItemType Directory -Path "$output\$name\Saved\Config\Windows" -Force
        @('[/Script/Engine.Engine]', 'bUseFixedFrameRate=True', 'FixedFrameRate=120',
          '[Audio]', 'UnfocusedVolumeMultiplier=1.0', '[ConsoleVariables]',
          'au.nrt.RenderEveryTick=0', 'au.NeverMuteNonRealtimeAudioDevices=1') |
            Set-Content -LiteralPath "$config\Engine.ini" -Encoding ascii
        $sound = @('-DeterministicAudio','-AllowAudio')
        if ($Packaged) {
            # -Deterministic forces 30 Hz in Shipping and takes precedence over FixedFrameRate.
            $clock = @('-FixedSeed','-CarLogEveryFrame')
        } else {
            $clock = @("`"$project`"", '-game', '-UseFixedTimeStep', '-FPS=120')
            $sound += @('-ExecCmds="au.nrt.RenderEveryTick 0,au.NeverMuteNonRealtimeAudioDevices 1"',
                        '-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0')
        }
    }
    if ($Packaged -and $test -match '^(bump|step_|phase_|spatial_|skidpad_(left|right))') {
        $clock = @('-UseFixedTimeStep','-FPS=120')
    }
    $options = $clock + $render + $sound + @(
        '-unattended', '-nosplash',
        "-UserDir=`"$output\$name`"", "-CarTest=$test", "-CarReportPath=`"$report`""
    )
    if ($extra) { $options += $extra }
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
    if ($test -eq 'note_sweep' -and (Get-Item -LiteralPath "$fixture\stems.f32").Length -ne 120*400*3*4) {
        throw "Unexpected sweep length"
    }
    # The driving result is written before EndPlay drains the recording.
    # Check the editor log after process exit so a dropped batch fails the test.
    if (!$Packaged -and $ProTelemetry) {
        $sessionLog = "$output\$name\Saved\Logs\CarSim.log"
        if (Select-String -LiteralPath $sessionLog -Quiet -Pattern 'Incomplete telemetry|Telemetry backlog full|Recording drained: .*game_thread=[1-9]') {
            throw "Telemetry write failure in $sessionLog"
        }
        if ($test -in @('rally','brake_turn','telemetry_review') -and
            !(Select-String -LiteralPath $sessionLog -Quiet -Pattern 'Recording drained: writes=[1-9]\d* game_thread=0 driver=[1-9]\d* physics=[1-9]\d* setup=[1-9]')) {
            throw "Missing Pro telemetry drain in $sessionLog"
        }
    }
    if ($test -eq 'telemetry_review') {
        $log = Get-ChildItem -LiteralPath "$output\$name\Saved\Telemetry" -Filter '*.html' | Select-Object -First 1
        $page = Get-Content -LiteralPath $log.FullName -Raw -Encoding utf8
        $extensions = @{ payload = 'csv'; physics = 'csv.physics.csv'; settings = 'csv.setups.jsonl' }
        foreach ($id in 'payload', 'physics', 'settings') {
            if ($page -notmatch ('<script id="' + $id + '"[^>]*>([^<]*)</script>')) { throw "Missing $id" }
            if ($id -eq 'physics' -and !$ProTelemetry) { continue }
            $data = [Convert]::FromBase64String($Matches[1])
            if (!$data.Length -or $data[-1] -ne 10) { throw "Incomplete $id" }
            # Driving resumes during export, so the recording can have additional rows.
            $recording = [IO.File]::ReadAllBytes([IO.Path]::ChangeExtension($log.FullName, $extensions[$id]))
            if ($data.Length -gt $recording.Length -or [Convert]::ToBase64String($recording, 0, $data.Length) -cne $Matches[1]) {
                throw "Exported $id differs from the recording"
            }
        }
    }
    if ($audioMetric -and !($result.$audioMetric -gt 0)) {
        throw "Missing or silent $audioMetric in $report. Check the build supports $test."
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
    if ($test -eq 'physics') {
        if (!$Packaged) { throw 'Use -Packaged or -PackageDir for the Win64 physics benchmark.' }
        . "$PSScriptRoot\PhysicsBenchmarks.ps1"
        Invoke-PhysicsBenchmarks
        continue
    }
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
