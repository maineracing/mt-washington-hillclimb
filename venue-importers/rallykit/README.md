# RallyKit importer

Use Node.js 24 from the simulator repository root. Pass the external project directory. No npm install or Blender process is needed.

```sh
node venue-importers/rallykit/import.mjs ../rally-maps
node venue-builder/serve.mjs
```

Open the [local Venue Builder](http://127.0.0.1:8150/) and choose **RallyKit** from **Asset library**. If the server is already running, reload after importing. Export any draft changes before reloading.

## Try it on Mini Rally

1. Choose **RallyKit · Course controls**, select **Start board**, set station to 150 m and offset to 6 m, then click **Add object**. Try the opposite side with -6 m. Adjust yaw to turn the model in the preview.
2. Choose **Export placements.json**. Review the download and save it beside the generated catalog in `unreal/CarSim/Saved/RallyKit/`. Keep a copy of hand-authored placements outside Saved before cleaning build data. Reload the builder to see the installed placements, or restart the editor game and select Mini Rally.
3. **Export venues.json** includes the base routes, added hills and built-in objects. RallyKit placements are separate. If you also edited the base or added a hill, apply both exports. To remove the optional placements, move `placements.json` out of the library directory or replace it with an empty routes list.

A placement file describes all installed RallyKit placements. Route keys and asset IDs stay independent of filenames on the contributor's machine.

```json
{
  "schema_version": 1,
  "library": "rallykit",
  "routes": [
    {
      "key": "maineracing.mini-rally/forest",
      "objects": [
        {"asset": "rallykit.start-board", "station_m": 150, "offset_m": 6}
      ]
    }
  ]
}
```

Stations, offsets, height and yaw follow the [builder convention](../../venue-builder/README.md#placement-format). The combined limit is 512 placements per route. The loader also limits the total size of the RallyKit model files referenced by a route to 64 MiB, counting repeated placements. Each imported object creates a separate procedural mesh. Profile dense scenes before distribution.

## Project boundary

The importer reads the four catalogs in `RallyKit/assets/` and their GLB files. Keep the GLB basename stable when updating the source. For example, `GLB/start-board.glb` becomes `rallykit.start-board`. The filename must start with a lowercase letter and use lowercase letters, digits or hyphens. Changing the display name preserves placement references.

| Input | Builder collection |
| --- | --- |
| `catalog.json` | Course controls |
| `weekend.json` | Rally Weekend |
| `service.json` | Service park |
| `vsc.json` | Vermont SportsCar |

The source project stays read-only. Only converted files, thumbnails and metadata are written to the ignored `unreal/CarSim/Saved/RallyKit/` directory. The game and builder work without the source checkout after import. Updating the import swaps the catalog after successful conversion and leaves placements alone. Files from older imports may remain for reuse.

The standard build excludes the library. For a separate game installation, the loader looks under that game's project Saved directory, in `RallyKit/`. Keep `catalog.json`, `models/` and `placements.json` together. The builder uses the editor project's Saved directory. Missing dependencies or invalid route references cause the optional placements to be ignored. An unreadable mesh is skipped at spawn. The original venue catalog stays usable.

## Supported geometry

The converter targets the RallyKit Blender exports with metre units and Blender +Y forward. It flattens hierarchical translation, rotation and scale, transforms normals, and converts indexed GLB geometry to a local static mesh. At zero yaw the model faces approaching traffic. GLB Y-up coordinates become local (Z, -X, Y) metres. Unreal converts to centimetres at placement. Images for the library and yaw previews use the same vertices.

The renderer uses material base colors. Texture maps, transparency, lighting effects and skeletal animation are omitted. Rigged figures appear in their bind pose. Every imported model is visual only, including traffic cones and vehicles. Use the base physics cones or solid barriers when collision is needed. The importer does not load road geometry, event schedules or source placement files. Vehicle measurements are retained as metadata for a [future car importer](../../docs/vehicle-import.md).

## Verify

```sh
node venue-importers/rallykit/test.mjs
node venue-builder/test.mjs
```

After importing and building the Windows Unreal editor module, run the following in PowerShell. The first test places the library on Mini Rally in an isolated save directory. The second checks the standard game without the optional content.

```powershell
./platforms/windows/Test-Drive.ps1 -Tests venues -RallyKit
./platforms/windows/Test-Drive.ps1 -Tests venues,rally
```
