# Loaded by Test-Drive.ps1. Use its packaged launcher and fresh, isolated user directories.
function Invoke-PhysicsBenchmarks {
    $batch = New-Item -ItemType Directory -Path "$output\physics"
    (Get-FileHash -LiteralPath $exe).Hash | Set-Content "$batch\executable.sha256"
    $baseline = @{}
    foreach ($row in Import-Csv -LiteralPath "$root\benchmarks\win64-v3.csv") {
        $baseline.Add($row.case, $row)
    }
    $ids = [Collections.Generic.HashSet[string]]::new()
    $seen = [Collections.Generic.HashSet[string]]::new()
    $differences = [Collections.Generic.List[string]]::new()
    $failures = [Collections.Generic.List[string]]::new()

    function Invoke-PhysicsCase {
        param([string]$Test, [string]$Name = $Test, [string]$Reference, [string[]]$Flags)
        try {
            $report = Invoke-DrivingTest -test $Test -name "physics\$Name" -extra $Flags
        } catch {
            # Preserve independent measurements after a failed simulator assertion.
            $file = "$batch\$Name.json"
            if (!(Test-Path -LiteralPath $file)) { throw }
            $failed = Get-Content -Raw -LiteralPath $file | ConvertFrom-Json
            if ($failed.test -ne $Test -or $failed.passed -ne $false) { throw }
            $failures.Add($Name)
            Write-Warning $_.Exception.Message
            return
        }
        if ($Test -eq 'hill_ride' -and ($report.recoveries -ne 0 -or $report.station_m -ne 11908)) {
            throw "Incomplete or recovered hill run in $Name"
        }
        if ($Test -eq 'hill_climb' -and ($report.road_probes -ne 29775 -or $report.road_probe_failures -ne 0)) {
            throw 'Hill road coverage changed'
        }
        if (!$Reference) { Write-Host "PASS $Name"; return }

        # Step studies wrap the experiment. The regular bump and skidpad tests return it directly.
        $run = if ($report.run) { $report.run } else { $report }
        $c = $run.conditions
        $m = $run.metrics
        $expected = $baseline[$Reference]
        $modelMatches = if ($Reference -eq 'legacy') {
            $c.wheel_contact_model -eq 'legacy_raycast_v1'
        } else {
            $c.wheel_contact_model -eq 'unilateral_rolling_v1' -and $c.damper_model -eq 'lab_rebound_relief_v3'
        }
        if (!$expected -or !$run.completed -or $run.sample_schema_version -ne 2 -or
            !$run.run_id -or !$ids.Add($run.run_id) -or !$m.sampling_valid -or
            !$m.static_support_valid -or !$m.speed_valid -or !$modelMatches -or
            $c.course_digest_md5 -ne $expected.course_md5 -or
            [Math]::Abs($c.physics_step_s * [int]$expected.hz - 1) -gt 0.000001) {
            throw "Unexpected setup, clock, course or invalid run in $Name"
        }
        if ($Test -like 'skidpad_*') {
            if (!$m.tracking_valid -or !$m.steady_state_valid) { throw "Invalid circle in $Name" }
        } elseif (!$m.crossed_all_bumps -or $c.course.measurement_start_x_m -ne 42 -or
                  $c.course.measurement_end_x_m -ne 83 -or $c.course.vertical_acceleration_filter_hz -ne 10) {
            throw "Unexpected bump measurement in $Name"
        }
        $samples = Join-Path "$batch\$Name\Saved\Experiments" (Split-Path -Leaf $run.samples_csv)
        $hash = (Get-FileHash -LiteralPath $samples).Hash
        [void]$seen.Add($Reference)
        [pscustomobject]@{
            case=$Name; run_id=$run.run_id; samples_sha256=$hash; reference=$Reference
            peak_m_s2=$m.vertical_acceleration_filtered_peak_m_s2; heave_cm=$m.body_heave_peak_cm
            pitch_deg=$m.pitch_excursion_peak_deg; inward_m_s2=$m.lateral_acceleration_inward_mean_m_s2
            yaw_deg_s=$m.yaw_rate_inward_mean_deg_s; steer_deg=$m.front_roadwheel_angle_inward_mean_deg
        } | Export-Csv -Append -LiteralPath "$batch\observed.csv"
        if ($hash -ne $expected.samples_sha256 -or $m.sample_count -ne [int]$expected.samples) {
            $differences.Add($Name)
            Write-Warning "Sample drift in $Name"
        } else { Write-Host "PASS $Name" }
    }

    Invoke-PhysicsCase bump legacy legacy -Flags '-CarLegacyContact'
    Invoke-PhysicsCase bump -Reference bump
    foreach ($rate in 120,240,480) {
        foreach ($lane in 'step_bump','step_smooth') {
            $key = "${lane}_$rate"
            foreach ($i in 1..3) {
                Invoke-PhysicsCase $lane "${key}_$i" $key -Flags "-CarStudyHz=$rate"
            }
        }
    }
    foreach ($i in 1..3) {
        Invoke-PhysicsCase bump "trace_$i" bump -Flags '-HillRideTrace'
        foreach ($direction in 'skidpad_left','skidpad_right') {
            Invoke-PhysicsCase $direction "${direction}_$i" $direction
        }
        Invoke-PhysicsCase hill_ride "summit_$i" -Flags '-HillRideTrace'
    }
    foreach ($segments in 32,64,128) {
        Invoke-PhysicsCase spatial_smooth "segments_$segments" "segments_$segments" -Flags @(
            '-CarStudyHz=120', "-CarSpatialSegments=$segments")
    }
    foreach ($q in 0..3) {
        Invoke-PhysicsCase phase_smooth "phase_$q" "phase_$q" -Flags @(
            '-CarStudyHz=120', '-CarSpatialSegments=64', "-CarPhaseQuarter=$q")
    }
    foreach ($lane in 'hill_ride_sharp','hill_ride_smooth') {
        Invoke-PhysicsCase $lane
        Invoke-PhysicsCase $lane "${lane}_trace" -Flags '-HillRideTrace'
        Invoke-PhysicsCase $lane "${lane}_base" -Flags @('-HillRideTrace','-HillBaseRide')
    }
    foreach ($case in 'rally_balance','rally_brake') { Invoke-PhysicsCase $case -Flags '-HillRideTrace' }
    foreach ($case in 'hill_shoulders','tire_types','seasons','pad_features','hill_climb',
                      'bump_geometry','bump_smooth_geometry','bump_unsupported','spring_comparison',
                      'skid_comparison','workflow','dirt_pad') { Invoke-PhysicsCase $case }
    Invoke-PhysicsCase bump_smooth -Reference bump_smooth
    if ($seen.Count -ne $baseline.Count -or $ids.Count -ne 37) { $failures.Add('incomplete facility coverage') }
    if ($differences.Count) { $failures.Add("sample drift in $($differences -join ', ')") }
    if ($failures.Count) { throw "Check $batch for failures in $($failures -join ', ')" }
    Write-Host "PASS 60 packaged cases including $($ids.Count) matching facility recordings"
}
