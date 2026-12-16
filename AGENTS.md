# CarSim project instructions

## Single public checkout

The simulator and vehicle-lab companion share one public Git repository.
Use this tracked file on Windows and Mac. No external policy installer or
private checkout is required. Keep features modular with independent tests
and documentation. Prefer the existing recording interface. Keep companion
code outside Unreal Content and independent of simulator builds.

## Personal data and publication

- Keep recordings, notes, databases, calibration, pairing files, credentials,
  exports, screenshots, videos, logs and generated reports outside Git and
  release packages. Use synthetic fixtures for tests. Keep confidential
  experiments outside this checkout. Review provenance before importing code.
- Unreal stages Content/Data even for ignored files. Inspect staged changes
  and run python -B scripts/check_public.py --staged before committing.
  Before packaging run python -B scripts/check_public.py in a clean checkout
  and inspect the packaging list. Commit and push only when authorized.
- Use a private share outside Git for optional notebook sync. Click Sync now
  on sender then receiver. Keep sanitized handoff notes in a separate handoff
  subfolder on that share. Never share credentials or live databases.

## Switching between Windows and Mac

Use local clones. Check git status -sb and git remote -v, fetch and pull
clean branches with git pull --ff-only. Preserve changes and resolve
divergence deliberately. Never auto-reset or force-push. Record the branch,
commit, unpublished work, tests and next steps before switching machines.
Build locally when needed. Match revisions, assets, settings and scenario
for comparisons. Companion changes alone need no simulator rebuild.
Run the checks in vehicle-lab/README.md for companion work.

## Use Racing Research when improving the simulator

Before changing simulator behavior in Unreal or the browser, check the sibling
`../racing-research` project for relevant
findings. This includes vehicle physics, handling, force feedback, telemetry,
road surfaces and track generation.

1. Search the research project's `docs/`, `benchmarks/`, `specifications/` and
   `experiments/` for the topic. Start with its `README.md` and check
   `references.lock.json` for the revisions studied. Prefer newer, reproducible
   results over earlier proposals. If the checkout or relevant evidence is
   missing, say what is unavailable and proceed with local evidence where possible.
2. Compare the research conditions with the active simulator code, preset,
   `configs/baseline_setup.json` and `configs/parameter_provenance.json`.
   Check units, axis conventions and model differences. Distinguish measured
   inputs, assumptions, source inspection and runtime results. Agreement between
   simulations alone cannot establish real-world accuracy.
3. Identify the behavior to improve and a measurable acceptance test. Preserve
   the existing baseline, compare before and after under matched conditions and
   run relevant checks from `README.md` and `.github/workflows/source-checks.yml`.
   Report runtime coverage separately from source checks.
4. In the change summary, cite the research file and relevant revision or run ID,
   explain how the evidence influenced the decision, and report results and
   remaining uncertainties. For unresolved questions, give Racing Research a
   focused follow-up with the scenario, inputs and measurements needed.

## Starting points

- For tire contact and suspension, see `docs/chrono-vdrift-review.md`,
  `benchmarks/bump.md` and `specifications/bump.md` in Racing Research.
  Use Chrono to investigate individual effects. Preserve the original bump
  window when testing changes to the settling measurement.
- For drivetrain work, consult the VDrift findings in the same review. Verify
  which axle a split describes with asymmetric cases such as 35/65 and 65/35.
  Distinguish nominal allocation from delivered torque. Check which quantities
  each platform actually models before sharing parameters.

## Project boundaries

Racing Research owns external checkouts, version pins, experiments and raw
telemetry. Treat it as read-only during simulator work unless the user requests
an update there. Keep simulator builds, tests and releases independent of that
checkout. Implement approved public changes here and review licensing and provenance before
incorporating third-party code, data or assets. Keep local traces and binaries
out of commits.
