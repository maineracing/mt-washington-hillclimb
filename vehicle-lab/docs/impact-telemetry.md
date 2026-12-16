# Impact telemetry

Use a simulator built with impact recording and open the notebook.
After saving a drive, refresh the notebook and choose the run as A.
Use the event list or the previous and next buttons to inspect each marker.

Amber hit markers show the Unreal actor and component, instance index when
available, approximate chassis region, normal impulse in N·s and horizontal
speed before the marker and minimum speed from the marker through 50 ms. Repeated contacts with the same ID less than
150 ms apart share a marker. The first impulse is shown, not a total.
A batch can contain more than one impact. The displayed speeds describe
the batch and may miss the start of a collision.

Red markers flag a drop of at least 25 km/h in at most 200 ms ending at
7 km/h or less, with no recorded chassis hit from 50 ms before the qualifying
speed to 100 ms after the stop. These thresholds are review heuristics.
A nearby contact does not prove causation. Resets, missing callbacks and
unmarked discontinuities can produce warnings. Checks stay within a run,
skip intervals over 120 ms and rearm at 25 km/h. Older files say impact
