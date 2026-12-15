# Shared assets

All measured courses can reuse entries from the [game catalog](../unreal/CarSim/Content/Data/shared-assets.json). The [Venue Builder](../venue-builder/README.md) and the [Unreal placement code](../unreal/CarSim/Source/CarSim/CarSharedAssets.cpp) read this same file. Reference each object by its stable ID in the route. Keep one copy of each mesh in the base content.

## Optional RallyKit library

The [RallyKit importer](../venue-importers/rallykit/README.md) adds static course controls, people, paddock equipment and parked vehicles from a separate rally-maps checkout. It uses `rallykit.*` IDs and local storage outside the standard build. The base objects below remain available without the import.

## Available objects

| IDs | In-game behavior |
| --- | --- |
| `cone.orange`, `cone.blue`, `cone.yellow` | Movable [physics cones](../unreal/CarSim/Source/CarSim/CarCone.cpp) with striped shells, weighted bases and reset support |
| `road.edge-post` | Visual roadside marker. The original baked mountain posts have separate breakaway behavior. |
| `road.gravel`, `rock.granite` | Decorative gravel scatter and rock |
| `grass.woodland`, `grass.alpine` | Ground cover |
| `tree.spruce`, `tree.fir`, `tree.paper-birch`, `tree.maple` | Individual trees, also available for instanced scenery |

The game groups imported `mesh` placements by asset and disables their collision. Use the level's surface materials to control tire grip.

## Rally props

Use these IDs on any measured road. At zero yaw, signs and banners face approaching drivers. Tape, fencing and barriers run along the road, centered at the station. A positive offset puts the prop on the driver's right. Check clearance on curves and slopes in Unreal.

| Builder category | IDs | Placement and behavior |
| --- | --- | --- |
| Signs | `rally.chevron-left`, `rally.chevron-right` | Place opposite the direction of the turn so drivers can see the arrow on the outside of the bend. |
| Signs | `rally.warning`, `rally.jump` | Triangular hazard and jump warnings. Place before the hazard. |
| Boundaries | `rally.tape`, `rally.fence` | A 6 m strip of tape or a 3 m spectator rail. Both are visual markers. |
| Boundaries | `rally.hay-bale`, `rally.tire-wall` | Fixed collision boxes measuring 1.5 × 0.8 × 0.78 m and 2.1 × 0.7 × 0.88 m respectively. Both block vehicles. |
| Gates | `rally.start`, `rally.finish` | Gantries with 12 m openings. Set offset to zero to straddle the road. |
| Gates | `rally.timing-gate`, `rally.checkpoint` | A pair of sensors 12 m apart or a single roadside CP board. |
| People | `rally.marshal`, `rally.photographer`, `rally.spectator` | Static figures. Place behind tape or fencing and adjust yaw toward the road. |

Only the hay bale and tire wall have collision among these props. Gates and boards are visual cues. The route still controls lap and split timing. Mini Rally keeps its original [procedural scenery](../unreal/CarSim/Source/CarSim/CarRally.cpp), so check for duplicates before adding signs or gantries.

## Build a rally prop

1. In [rally.mjs](rally.mjs), call `start('my-prop')` inside `buildRallyProps` and use the shape helpers to construct the model. Work in metres with +X down the road, +Y right and +Z up. Center the pivot at ground level. Reserve the optional collision dimensions for fixed obstacles.
2. Add a matching entry to the [catalog](../unreal/CarSim/Content/Data/shared-assets.json). The builder uses `group` for filtering, `offset` for the initial lateral position in metres and `hint` for placement advice.

   ```json
   { "id": "rally.my-prop", "name": "My prop", "type": "rally", "group": "Signs", "offset": 5.5, "hint": "Faces approaching traffic." }
   ```

3. Run the following commands from the repository root. Include the generated [rally-props.json](../unreal/CarSim/Content/Data/rally-props.json) with the source and catalog changes. The builder previews and [Unreal renderer](../unreal/CarSim/Source/CarSim/CarRallyProps.cpp) read the same geometry. Unreal uses the existing VehicleLab `M_Color` material.

   ```sh
   node shared-assets/build.mjs
   node shared-assets/build.mjs --check
   node venue-builder/test.mjs
   ```

4. Reload the builder, place the prop, export and [test the route](../venue-builder/README.md#validate-and-submit). For a new solid obstacle, include its expected collision behavior in the builder and native venue tests.

## Imported scenery

Existing meshes remain at their original `/Game/VehicleLab/HillClimb` paths to preserve references in released maps. The catalog lets venues use the same files without copying them. The binary assets are supplied by the [full project archive](../README.md#download-and-drive).

## Add a mesh or cone

1. Check the catalog first. Only add content you can redistribute with the project. Record the author, source, license, attribution and any modifications in [CREDITS.md](../CREDITS.md).
2. For a new static mesh, use Unreal's import tools. Prefer a dedicated path such as `/Game/Shared/Props/SM_DistanceBoard`. Use centimetres, +Z up, +X forward, a ground-level pivot and applied scale. Check size beside the player car. Set up materials and appropriate LODs. Keep venue-specific buildings and landmarks with their map.
3. Add a single entry to the catalog's `assets` array. Use a unique, lowercase ID and a short display name. Supply a long package path without the extension or object suffix. The mesh must have the same name as its package. This sample assumes the asset has been imported.

   ```json
   { "id": "road.distance-board", "name": "Distance board", "type": "mesh", "mesh": "/Game/Shared/Props/SM_DistanceBoard" }
   ```

   For a new cone color, reuse the existing geometry and give the six-digit RGB value without a hash mark.

   ```json
   { "id": "cone.green", "name": "Green cone", "type": "cone", "color": "36BC77" }
   ```

4. Include the asset and its dependencies in the Unreal project archive. The existing build always cooks `/Game/VehicleLab`. For meshes outside it, include their directory in [DefaultGame.ini](../unreal/CarSim/Config/DefaultGame.ini) under `[/Script/UnrealEd.ProjectPackagingSettings]`, for example `+DirectoriesToAlwaysCook=(Path="/Game/Shared")`. Catalog strings alone do not guarantee cooking. Keep generated builds and unreviewed binaries out of Git.
5. Reload the builder. Place the asset on a test route and export the manifest. Run the [checks](../venue-builder/README.md#validate-and-submit). Test the asset in the editor and a freshly packaged build. Inspect its orientation, height, visibility, reset behavior and performance. A missing mesh produces a log warning and is skipped. An unknown asset ID invalidates the manifest.

A new interactive object type requires native support for spawning, collision, reset and cleanup plus updates to validation and builder controls. Keep IDs stable across releases so existing routes keep working.
