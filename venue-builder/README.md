# Venue Builder

Use the local builder to place [shared assets](../shared-assets/README.md) along existing roads and register additional built-in hill levels. It works in a source-only checkout with Node.js 24. No package install, Unreal Editor or asset download is needed to edit placements.

From the repository root, run the following command and open [Venue Builder](http://127.0.0.1:8150/).

```sh
node venue-builder/serve.mjs
```

The server listens on loopback and serves the editor files, route manifest, shared catalog, rally geometry and locally installed RallyKit library. Set `PORT` to choose a different port. Press Ctrl+C in the terminal to stop it. Reloading the page reads the files on disk and discards unexported edits.

## Optional RallyKit assets

Run `node venue-importers/rallykit/import.mjs ../rally-maps` from the simulator root. Reload and choose **RallyKit** from **Asset library**. Preview or place a model, then use **Export placements.json** for RallyKit objects. Save the download in `unreal/CarSim/Saved/RallyKit/` beside the generated catalog. Base route changes still use **Export venues.json**. Keep a backup of any hand-authored placements before cleaning Saved. See the [import guide](../venue-importers/rallykit/README.md) for details.

## First exercise — add a marker to Mini Rally

1. Open **Mini Rally**. The 14 original orange cones are seven pairs read directly from [venues.json](../unreal/CarSim/Content/Data/venues.json).
2. Choose **Blue cone**. Set **Station** to `150` and **Offset** to `-4.2`. The dashed icon previews the object. Click **Add object**. The count should increase to 15.
3. Click the new cone in the diagram or the list. Change the offset to `4.2` and press **Save changes**. Use **Undo** to return it to the left. Choose **Remove** while editing to delete a draft placement.
4. Click **Export venues.json**. The file contains the base catalog with saved changes. Optional RallyKit objects are exported separately. Review the diff against the [source manifest](../unreal/CarSim/Content/Data/venues.json) and apply the intended edits. A contributor working on a single route can copy just its `objects` array to avoid overwriting unrelated changes.
5. Run the checks below. Restart the native game with the matching editor build, start Mini Rally and check both alignment and collision. Press **R** to verify that a knocked-over cone returns home. Rebuild the package for distribution.

The diagram straightens the road so stations are easy to compare. **+** zooms around the current station. The slider pans along the road. The road edges and symbols are schematic. Check actual road width, terrain, clearance and object pivots in Unreal.

## Place rally props

Search **Shared assets** by name or ID, or filter by **Signs**, **Boundaries**, **Gates** or **People**. Choose **Base assets** for cones and scenery. Selecting a rally prop shows its model, suggested offset and collision behavior. Adjust **Yaw** to rotate the preview.

Try a short spectator area on a test route. Place **Safety tape** at station `150` with offset `6`, then a **Spectator** at the same station with offset `10`. Click **Add object** after each placement. The tape covers stations 147 through 153 on a straight. Change both offsets to negative values to move the area to the left.

The hay bale and tire wall are fixed obstacles. People, tape and fencing are decorative. Start and finish gantries and the paired timing gate default to zero offset so they span the road. Placing them leaves timing unchanged. See the [rally prop reference](../shared-assets/README.md#rally-props) for IDs and dimensions.

## Placement format

Use this array as the value of a measured route's `objects` field. It puts a pair of cones on either side of a gravel road with a post on the right.

```json
[
  { "asset": "cone.orange", "station_m": 87, "offset_m": -4.2 },
  { "asset": "cone.orange", "station_m": 87, "offset_m": 4.2 },
  { "asset": "road.edge-post", "station_m": 92, "offset_m": 5, "height_m": -0.1, "yaw_deg": 15 }
]
```

| Field | Meaning |
| --- | --- |
| `asset` | ID in [shared-assets.json](../unreal/CarSim/Content/Data/shared-assets.json) |
| `station_m` | Metres along the route from the start. Stay between zero and `length_m`. On loops the finish coincides with the start. |
| `offset_m` | Lateral metres relative to driving direction. Left is negative, right positive. Range −100 to 100. |
| `height_m` | Optional vertical adjustment in metres, −20 to 20. Defaults to zero. |
| `yaw_deg` | Optional mesh rotation relative to the road heading, −180 to 180 degrees. Defaults to zero. Cones stand upright. |

Mini Rally samples the procedural ground at the offset. Circuit and hill placements use road elevation, so sloping shoulders may need height adjustment. Unreal skips objects beyond the measured route and logs a warning. Keep clear of the starting grid and avoid overlapping physics cones. The route limit is 512 placements. Dense forests and ground cover belong in the level or the procedural generator.

## Add a hill or contribute a map

**Add hill** appends an entry to the manifest. Supply a unique venue ID, name, Unreal map path and estimated length. The new hill can immediately receive placements. The [route specification](../docs/venues.md) covers the baked road, split timing, map cooking and record paths. Create the terrain, collision, road and course actor in Unreal first. Include the new map and its dependencies in the asset distribution. The builder edits the catalog and placements only.

The editor lists Circuit, Mini Rally, Mount Washington and any additional measured hills. It preserves all three open pad entries on export. Pads have no road station axis. Their native generators control object layouts.

## Validate and submit

```sh
node shared-assets/build.mjs --check
node venue-builder/test.mjs
pwsh -File scripts/Test-Venues.ps1
```

PowerShell 7.4 or newer checks the schema, references and all base routes. For a local Unreal build, run `./platforms/windows/Test-Drive.ps1 -Tests venues,rally,hill_climb` from PowerShell. Include the route key, asset IDs, a screenshot and the checks performed in the pull request. For new meshes include source and license details and follow the [shared asset guide](../shared-assets/README.md).
