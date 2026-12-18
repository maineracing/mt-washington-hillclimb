# Performance Lab

Run a freshly built Win64 Development editor with the local Vehicle Lab content.
The runner uses Python 3.9+ and UE 5.8. Set `UE_ENGINE_ROOT` if the engine is
outside the default Windows installation. Each scenario runs alone with a fresh
user directory, a fixed seed, no physical wheel, no audio and a rendered
1280 × 720 offscreen viewport by default. Use `--resolution 1080p` or
`--resolution 1440p` for larger runs. The runner verifies the actual viewport.
Keep background load, driver, power mode and
shader cache state consistent. Run once to warm caches before comparing builds.

```powershell
python -B scripts/performance_lab.py --scenarios garage surface
python -B scripts/performance_lab.py --repeat 3
```

The script prints a new directory under `builds/performance/`. Open its
`index.html` for medians and individual trials. Follow a run link for the raw
frame CSV. Each trial also has a driving test result and metadata under
`Saved/Tests`. Keep these files local. The runner records Git revision, local
edit status and module hash. Always rebuild after source changes because Git
status cannot establish which code went into an existing binary.

| Scenario | Measurement window |
| --- | --- |
| rally | Full Mini Rally AI lap with wear enabled. Requires gravel and soil driving and surviving tire prints. |
| hill | First 300 m of Mount Washington with scenery and the acceptance driver. |
| morton | First 300 m of Morton Cutoff. Verifies the route key and populated forest. |
| surface | Surface Lab crossing with paved, gravel, soil and wet gravel axle transitions. |
| garage | Tracks and setups menus, preset application and baseline restoration. |

Use `--distance 0` for full hill and stage runs, or choose a positive distance
in metres. The distance applies to both routes. Morton requires the local
`~/MaineRacing/Stages/nefr-2021-morton-cutoff.mrstage` pack or `--stage PATH`.
Only that pack is copied into the isolated stage directory. Select built-in
scenarios explicitly if the pack is unavailable.

## Comparing runs

Use the directory printed by the first run as the baseline. This example
returns a nonzero exit status if median mean or p99 frame time increases by
more than 10 percent. The threshold is optional. Choose one after measuring
repeatability on the target machine.

```powershell
python -B scripts/performance_lab.py --repeat 3 --baseline builds/performance/BATCH --max-regression-pct 10
```

Compare the same engine, CPU, GPU, RHI, viewport, content, configuration,
scenario length, route and initial setup. A changed module is expected across
revisions. Each percentage is relative to the baseline median. Higher FPS
and 1% lows are better. Lower durations, memory and spike counts are better.
Missing samples or a zero baseline have no percentage.

## Comparing Morton rendering

Run this once before changing the renderer. Rebuild and repeat with
`--baseline` pointing to the first output directory.

```powershell
python -B scripts/performance_lab.py --scenarios morton --diagnostics
```

Use the default 300 m or a longer drive. A separate process captures 240
frames of GPU counters starting at tick 180 and saves unedited chase views
at ticks 120, 600, 1200 and 1800. This keeps readback and profiling out of
the timed drive. GPU pass times can overlap. The report pairs screenshots
when both runs include diagnostics and stations differ by less than 5 cm.
Keep both folders for the links to work. Check distant canopy gaps, shadows
on the road and the skyline. Still frames cannot establish smooth transitions.

The rendering table shows average RHI draws and submitted primitives per
frame across passes, sampled peak local GPU memory, total observed garbage
collection time and registered stage instance counts. Trees are included
in the hierarchical instanced mesh count. These counts describe loaded
geometry, independent of which instances are visible in a frame.

On enhanced Morton Cutoff the canopy keeps the same placement and 300/600 m
cull distances. Trees more than 24 m beyond the road shoulder receive light
and shadows but skip shadow casting. The split uses the stage's road grid
at load time, so the boundary stays fixed as the car moves. This can lighten
shadows in the forest interior, across the road and on the car. Check long sightlines and open corners on longer drives.

## Reading the timings

- The simulation advances 1/60 s per tick. Each measured frame is the real
  elapsed time between game-mode ticks, including render backpressure. The
  first 60 intervals warm up the scene. FPS is measured frames divided by
  elapsed wall seconds. This measures rendering throughput under a fixed
  workload. Display presentation, player input latency and packaged performance
  need separate measurements.
- The 1% low uses the mean duration of the slowest 1% of frames rounded up
  to a whole frame. P99 uses nearest rank. Spikes count intervals over 1/30 s.
- Game and render are UE thread counters excluding idle time. GPU uses UE's
  reported frame cycles. Asynchronous timings may lag and overlap. Vehicle
  sums the elapsed time of Chaos vehicle ticks completed per game frame,
  including zero work when paused. It covers only the vehicle simulation.
  Never add the columns together. Missing timers display a dash.
- Log max is the largest game-thread time in one frame spent encoding and
  queuing telemetry batches. Each chart counts spikes where this takes over
  half the wall interval. The earlier synchronous build measured file writes
  and flushes instead. Use wall times for comparisons across the change.
  Background disk time and the final drain on exit fall outside this timer.
- After each process exits, the runner checks that all recording writes
  ran off the game thread and that the final file sizes match the submitted
  byte counts. It rejects incomplete sessions. The summary includes the
  number of background write attempts for each trial.
- Boot measures engine time to the first ready test tick. Entry is the first
  tick interval including synchronous scenario setup and may include other
  frame work. Neither measures completion of all asynchronous streaming.
  Memory is peak process physical usage sampled every 60 ticks.
- `python -B scripts/test_performance_lab.py` checks statistics, comparisons,
  incomplete captures and report generation using synthetic data without UE.
