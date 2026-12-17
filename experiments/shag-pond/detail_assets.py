"""Acquire only selected CC0 game assets, with hashes from the local Poly Haven manifests."""
from pathlib import Path
import hashlib,json,urllib.request
here=Path.home()/'VehicleLabExperiments/local/shag-review/detail'
here.mkdir(exist_ok=True,parents=True)
def read(url,limit=4*1024*1024):
    request=urllib.request.Request(url,headers={'User-Agent':'Vehicle Lab Unreal asset study'})
    with urllib.request.urlopen(request,timeout=45) as response:
        data=response.read(limit+1)
    if len(data)>limit:raise ValueError('Oversized download')
    return data
def manifest(name):
    path=here/(name+'.json')
    if not path.exists():path.write_bytes(read('https://api.polyhaven.com/files/'+name))
    return json.loads(path.read_text(encoding='utf-8-sig'))
def asset(item):
    url=item['url']
    size=item['size']
    name=url.split('/')[-1]
    if not (url.startswith('https://dl.polyhaven.org/file/ph-assets/') and
            isinstance(size,int) and 0<size<30000000 and name and Path(name).name==name and name!='..'):
        raise ValueError('Invalid asset metadata')
    path=here/name
    if path.exists() and path.stat().st_size!=size:raise ValueError('Unexpected cached asset size')
    data=path.read_bytes() if path.exists() else read(url,size)
    if len(data)!=size or hashlib.md5(data).hexdigest()!=item['md5']:raise ValueError('Asset verification failed')
    if not path.exists():path.write_bytes(data)
    print(path.name,hashlib.sha256(data).hexdigest(),flush=True)
fern=manifest('fern_02')
pine=manifest('pine_sapling_small')
road=manifest('stony_dirt_path')
mesh=fern['gltf']['1k']['gltf']
for item in (mesh,mesh['include']['fern_02.bin'],fern['Diffuse']['2k']['jpg'],fern['Alpha']['2k']['png'],pine['twig_alpha']['2k']['png'],pine['twig_diff']['2k']['jpg'],pine['bark_diff']['1k']['jpg'],road['Diffuse']['2k']['jpg'],road['nor_gl']['2k']['jpg']):
    asset(item)
sap=pine['gltf']['1k']['gltf']
asset(sap)
asset(sap['include']['pine_sapling_small.bin'])
