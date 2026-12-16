"""Repeat the three maneuvers without editing the regular driver's profile."""
from pathlib import Path
import subprocess,sys,uuid,webbrowser
here=Path(__file__).resolve().parent
out=Path.home()/'VehicleLabExperiments/local/surfaces'
series=[]
for n in range(3):
    series.append('trial-'+uuid.uuid4().hex[:12])
    print(f'Pass {n+1}/3',flush=True)
    subprocess.run([sys.executable,'-B',str(here/'run.py'),'CarSim-Surfaces',series[-1],'surfaces','surfacepower','surfaceturn'],check=True)
subprocess.run([sys.executable,'-B',str(here/'report.py'),*series],check=True)
webbrowser.open((out/'Tire comparison.html').as_uri())
