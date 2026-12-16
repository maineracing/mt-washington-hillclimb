# Fresh process, profile and Pro trace for every target, including rejected ones.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$PackageDir,
    [int[]]$Speeds = @(30,40,50,55,60,62,63,64,65,66,67,70),
    [ValidateRange(1,10)][int]$Repeats = 3,
    [ValidateRange(25,90)][int]$PulseKmh = 60,
    [switch]$Summit,
    [string]$OutputDir
)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath (Join-Path $PackageDir 'CarSim\Binaries\Win64\CarSim-Win64-Shipping.exe')).Path
if (!$OutputDir) {
    $OutputDir = Join-Path $PSScriptRoot ("..\..\builds\tests\cornering-" + (Get-Date -Format yyyyMMdd-HHmmss))
}
if (($Speeds | Where-Object { $_ -lt 25 -or $_ -gt 90 }) -or
    !($Speeds.Count -eq ($Speeds | Sort-Object -Unique | Measure-Object).Count)) {
    throw 'Specify distinct integer targets from 25 to 90 km/h.'
}
$root = (New-Item -ItemType Directory -Path $OutputDir).FullName
(Get-FileHash -Algorithm SHA256 -LiteralPath $exe).Hash | Set-Content -LiteralPath "$root\executable.sha256"
function Invoke-CornerCase([string]$Name, [string]$Test, [string[]]$Options) {
    $report = Join-Path $root "$Name.json"
    $caseDir = Join-Path $root $Name
    $clock = if ($Test -eq 'hill_ride') { @('-Deterministic','-HillRideTrace') } else { @('-UseFixedTimeStep','-FPS=120') }
    $flags = $clock + @('-nullrhi','-nosound','-unattended','-nosplash','-CarLogEveryFrame',
        "-CarTest=$Test", "-UserDir=`"$caseDir`"", "-CarReportPath=`"$report`"",
        "-RallyStageDir=`"$root\EmptyStages`"") + $Options
    $process = Start-Process -FilePath $exe -ArgumentList $flags -PassThru -WindowStyle Hidden
    if (!$process.WaitForExit(1200000)) { throw "Timeout in $Name" }
    $run = Get-Content -Raw -LiteralPath $report | ConvertFrom-Json
    # Some Shipping versions return zero even for a rejected lap.
    if ($run.test -ne $Test -or $process.ExitCode -notin 0,1 -or ($run.passed -and $process.ExitCode)) {
        throw "Bad launch in $Name"
    }
    if ($Test -eq 'skidpad_race') {
        # A tracking or stability rejection at high speed is a result. Clock,
        # setup, file, sampling and launch failures must never set the bracket.
        if ($run.protocol -ne 'race_circle_v1' -or !$run.execution_timing.physics_mode_restored -or
            !$run.metrics.static_support_valid -or !$run.samples_digest_md5 -or
            (!$run.passed -and $run.status -notmatch '^(Skidpad departure|Skidpad sampling)')) {
            throw "Invalid race test in $report"
        }
    } elseif (!$run.passed) { throw "Failed $Name" }
    Write-Output "$Name passed=$($run.passed) $($run.status)"
}

for ($i = 1; $i -le $Repeats; ++$i) {
    foreach ($direction in 'left','right') {
        foreach ($kmh in $Speeds) {
            Invoke-CornerCase "circle-$kmh-$direction-$i" skidpad_race @("-CarSkidDirection=$direction","-CarCircleKmh=$kmh")
        }
        foreach ($pulse in 'coast','trail','power') {
            Invoke-CornerCase "$pulse-$PulseKmh-$direction-$i" skidpad_race @(
                "-CarSkidDirection=$direction","-CarCircleKmh=$PulseKmh","-CarCirclePulse=$pulse")
        }
    }
    if ($Summit) {
        Invoke-CornerCase "summit-$i" hill_ride @()
        Invoke-CornerCase "nobar-$i" hill_ride @('-HillNoFrontBar')
    }
}
python -B "$PSScriptRoot\..\..\scripts\cornering.py" $root
if ($LASTEXITCODE) { throw "Telemetry check failed in $root" }
Write-Output "Checked $root"
