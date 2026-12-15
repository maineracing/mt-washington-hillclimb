# Base venues and routes

The desktop simulator ships with all six original Tracks choices. Building the game requires the same VehicleLab and Mapping assets as before. The main repo owns the [base manifest](../unreal/CarSim/Content/Data/venues.json), [v1 JSON Schema](../configs/venues.schema.json), [registry](../unreal/CarSim/Source/CarSim/CarVenues.cpp) and the native code that drives each course. The binary maps still come from the full Unreal project archive. No additional checkout or in-game download is needed.

A **venue** is a location. A **route** is one selectable layout or variant there. The route's **topology** tells tools whether it is a closed loop, a point-to-point road or an open area. Its **source** identifies the code or map supplying the actual driving geometry. Mini Rally is a loop with lap timing even though it uses rally surfaces.

| Base route key | Topology | Source | Geometry and timing |
| --- | --- | --- | --- |
| `maineracing.circuit/handling` | loop | `lab-spline` | TestPad's baked circuit spline, timed laps |
| `maineracing.mini-rally/forest` | loop | `terrain-spline` | JSON control points over the procedural forest floor, timed laps |
| `maineracing.mount-washington/summit-ascent` | point-to-point | `hill-map` | Streamed level with a baked road and practice splits |
| `maineracing.dynamics-pad/free-drive` | open | `lab-pad` | TestPad facility, free drive and experiments |
| `maineracing.dirt-pad/summer` | open | `dirt-summer` | Procedural summer pad |
| `maineracing.dirt-pad/winter` | open | `dirt-winter` | The same layout with packed snow and ice |

## Placing shared objects

Open the [Venue Builder](../venue-builder/README.md) to edit a measured route's optional `objects` array. Each placement references a [shared asset](../shared-assets/README.md) by ID, station along the route and lateral offset in metres. The builder and game use the same [catalog](../unreal/CarSim/Content/Data/shared-assets.json). The base Mini Rally is a working example. Open pads keep their procedural layouts.

## Editing the manifest

The top-level object has `schema_version: 1` and a `venues` array. Each venue has an `id`, display `name` and one or more `routes`. Each route has a local `id`, optional display `label`, short `description`, `topology`, `source` and a list of `surfaces`. The picker combines the venue name and route label. Keep names short enough to fit beside the route icon.

- The stable key is `venue-id/route-id`. Use lowercase ASCII IDs beginning with a letter, at most 64 characters per ID. Dots separate namespace components. Digits and hyphens are allowed. Keep the six base keys and their bindings intact. The original picker occupies the first six slots. Append additional venues after these.
- For timed routes, `length_m` is a display estimate and the upper limit for authored stations. Timing and recovery use the measured spline or baked road. For loops, `timing_half_width_m` is the allowed lateral distance from the centerline in metres. Lap progress and ghost validation read the same value. Original ghost signatures and hill record paths are preserved for the base configuration.
- For Mini Rally, `control_points_m` contains ordered local Unreal [X, Y] pairs in metres, starting at the grid. The generator adds elevation, converts to centimetres and closes the spline. Omit the repeated start point. The existing terrain spans X from −240 to 370 m and Y from −170 to 350 m. Keep the road and its shoulders inside it. `soil_start_pct` and `soil_end_pct` are increasing whole percentages along the lap. The road and HUD use the same interval.
- For a hill, `map` is an Unreal long package name under `/Game/`, without an extension. The level supplies an `ACarHillCourse` with uniformly spaced local road samples in centimetres, horizontal distance in metres, one or more increasing split stations strictly inside the route in metres and matching names. The current hill rules assume a 6.1 m wide road, and the finish panel fits four splits. The first road sample is the start. The last is the finish. Keep split data in the level so the registry and the road cannot disagree.
- For the dirt pads, `area_m` describes the displayed dimensions in metres. The native generator owns the layout. Surface labels describe the route and inform tire hints. Physical materials still determine wheel contact.

## Adding another built-in hill

Append a venue like the following to the array once its level exists. The example path is illustrative.

```json
{
  "id": "example.pine-ridge",
  "name": "Pine Ridge",
  "routes": [
    {
      "id": "ascent",
      "description": "Forest gate to the lookout",
      "topology": "point-to-point",
      "source": "hill-map",
      "map": "/Game/PineRidge/Maps/Ascent",
      "length_m": 3250,
      "surfaces": ["pavement"]
    }
  ]
}
```

Add the map to `MapsToCook` in [DefaultGame.ini](../unreal/CarSim/Config/DefaultGame.ini) and include its assets in the project distribution. The menu shows six routes per page. Use the arrows, D-pad or Next to move between pages. Each additional hill has its own record directory under `Saved/HillClimb/<venue-id>/<route-id>/`.

The registry loads the bundled file once per game process. Restart after editing it and repackage for distribution. An invalid manifest produces a registry error in the log and disables the picker. A missing hill level returns to the garage with a message.

The other sources use single facility actors and currently accept only their base route keys. A new independent circuit, rally layout or pad needs another geometry provider or a generalization of the existing one. The desktop game also discovers [external gravel stage packs](../venue-importers/rally-stage/README.md) at startup. These use a separate point-to-point provider and sit outside the bundled v1 manifest. General Unreal map pack installation remains future work. The browser game continues to use its own assets and road format.

## Checks

From the repository root, PowerShell 7.4 or later can check the schema, base keys, picker order and packaging entries without Unreal or the asset archive.

```powershell
./scripts/Test-Venues.ps1
```

On Windows, build the editor module with the [Windows guide](../platforms/windows/README.md), then run the native checks.

```powershell
./platforms/windows/Test-Drive.ps1 -Tests venues,controller,menu,rally,hill_climb,seasons
```

The `venues` test exercises the real picker and all six routes, verifies hill resume, and tests reordered and malformed manifests in memory. The `menu` test also checks rendered hit boxes. Add `-Packaged` after building a fresh Windows package to check the staged registry.
