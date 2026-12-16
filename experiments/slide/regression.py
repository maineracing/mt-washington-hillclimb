"""Compare a candidate simulation against a frozen, audited replay baseline."""
import json
import sys
from pathlib import Path

from compare import audit, compare, require, spread


def load(path):
    result=compare(path)
    require(result['repeatable'] is True,'Need three consistent launches for each case')
    case=json.loads((path/'case.json').read_text())
    signature={k:case[k] for k in ('start','end','hz','hold','source','metadata','commands','setup','reference')}
    first=result['runs'][0]
    signature.update(curve=first['curve'],fixed_first=first['fixed_first'])
    commands=[list(map(float,line.split(','))) for line in (path/'commands.txt').read_text().splitlines()[2:]]
    setup=json.loads((path/'setup.json').read_text())
    rows,_,_,_=audit(path/first['run'],case,commands,setup)
    return signature,rows


def regression(baseline,candidate):
    require(baseline.resolve()!=candidate.resolve(),'Choose two independent cases')
    a,x=load(baseline)
    b,y=load(candidate)
    require(a==b,'Different drive, controls, setup or protocol')
    # Same trajectory envelope as within-build repeatability. Do not interpret
    # movement outside the envelope as a physical improvement or degradation.
    delta,_=spread([x,y])
    print('Maximum change versus baseline:',delta)
    return delta['planar_m']<=.1 and delta['yaw_rate_deg_s']<=1 and delta['road_steer_deg']<=.25


if __name__=='__main__':
    if not regression(Path(sys.argv[1]),Path(sys.argv[2])):
        raise SystemExit('Behavior changed. Review both overlays and reference errors.')
