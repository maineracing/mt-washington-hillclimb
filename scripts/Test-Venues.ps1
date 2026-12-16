#requires -Version 7.4
# Source-only checks. Run from a checkout without Unreal or the asset ZIP.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$manifest = Join-Path $root 'unreal/CarSim/Content/Data/venues.json'
$schema = Join-Path $root 'configs/venues.schema.json'
if (!(Test-Json -LiteralPath $manifest -SchemaFile $schema)) { throw "Invalid $manifest" }

$base = [ordered]@{
    'maineracing.circuit/handling' = 'lab-spline'
    'maineracing.mini-rally/forest' = 'terrain-spline'
    'maineracing.mount-washington/summit-ascent' = 'hill-map'
    'maineracing.dynamics-pad/free-drive' = 'lab-pad'
    'maineracing.dirt-pad/summer' = 'dirt-summer'
    'maineracing.dirt-pad/winter' = 'dirt-winter'
}
$catalog = Get-Content -Raw -LiteralPath $manifest | ConvertFrom-Json
$library = Get-Content -Raw -LiteralPath (Join-Path $root 'unreal/CarSim/Content/Data/shared-assets.json') | ConvertFrom-Json
$assetIds = @{}
if ($library.schema_version -ne 1) { throw 'Unsupported shared asset catalog' }
foreach ($asset in $library.assets) {
    if ($asset.id -cnotmatch '^[a-z][a-z0-9.-]*$' -or $assetIds.ContainsKey($asset.id) -or !$asset.name) {
        throw "Bad or duplicate asset ID $($asset.id)"
    }
    if ($asset.type -ceq 'mesh') {
        if ($asset.mesh -cnotmatch '^/Game/([A-Za-z0-9_]+/)*[A-Za-z0-9_]+$') { throw "Bad mesh path $($asset.id)" }
    } elseif ($asset.type -ceq 'rally') {
        if ($asset.id -cnotmatch '^rally\.[a-z-]+$' -or !$asset.group -or !$asset.hint -or $null -eq $asset.offset) {
            throw "Invalid rally prop $($asset.id)"
        }
    } elseif ($asset.type -cne 'cone' -or $asset.color -notmatch '^[0-9a-f]{6}$') {
        throw "Bad asset type or cone color $($asset.id)"
    }
    $assetIds[$asset.id] = $true
}
$seen = @{}
$routes = [ordered]@{}
foreach ($venue in $catalog.venues) {
    if ($seen.ContainsKey($venue.id)) { throw "Duplicate venue $($venue.id)" }
    $seen[$venue.id] = $true
    foreach ($route in $venue.routes) {
        $key = "$($venue.id)/$($route.id)"
        if ($routes.Contains($key)) { throw "Duplicate route $key" }
        if ($route.source -ne 'hill-map' -and $base[$key] -ne $route.source) {
            throw "Unsupported facility route $key"
        }
        if ($route.source -eq 'terrain-spline' -and $route.soil_start_pct -ge $route.soil_end_pct) {
            throw "Invalid soil interval in $key"
        }
        # Match checkObjects in the builder. Rotation does not change position.
        $occupied = [System.Collections.Generic.HashSet[tuple[string,double,double,double]]]::new()
        foreach ($object in $route.objects) {
            $location = [Tuple]::Create([string]$object.asset, [double]$object.station_m,
                [double]$object.offset_m, [double]$object.height_m)
            if (!$occupied.Add($location)) {
                throw "Duplicate placement of $($object.asset) in $key at $($object.station_m) m"
            }
            if (!$assetIds.ContainsKey($object.asset) -or $object.station_m -gt $route.length_m) {
                throw "Unknown asset or placement past end of $key at $($object.station_m) m"
            }
        }
        $routes[$key] = $route
    }
}
foreach ($key in $base.Keys) {
    if ($routes[$key].source -ne $base[$key]) { throw "Missing or rebound base route $key" }
}
# Preserve the original six picker slots, including controller navigation and HUD hit boxes.
if ((@($routes.Keys)[0..5] -join ',') -ne ($base.Keys -join ',')) { throw 'Base picker order changed' }
$packaging = Get-Content -Raw -LiteralPath (Join-Path $root 'unreal/CarSim/Config/DefaultGame.ini')
foreach ($setting in @('+DirectoriesToAlwaysStageAsUFS=(Path="Data")',
        '+MapsToCook=(FilePath="/Game/VehicleLab/Maps/TestPad")',
        '+MapsToCook=(FilePath="/Game/VehicleLab/HillClimb/MountWashington")')) {
    if (!$packaging.Contains($setting)) { throw "Missing base packaging setting $setting" }
}
if ($routes['maineracing.mount-washington/summit-ascent'].map -cne '/Game/VehicleLab/HillClimb/MountWashington') {
    throw 'The base hill must load Mount Washington'
}
Write-Host "Validated $($seen.Count) venues and $($routes.Count) routes including all six base choices."
