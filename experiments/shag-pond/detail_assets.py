"""Acquire only selected CC0 game assets, with hashes from the local Poly Haven manifests."""
from pathlib import Path
import hashlib,json,urllib.request
here=Path.home()/'VehicleLabExperiments/local/shag-review/detail'
here.mkdir(exist_ok=True,parents=True)
def read(url):
    return urllib.request.urlopen(urllib.request.Request(url,headers={'User-Agent':'Vehicle Lab Unreal asset study'}),timeout=45).read()
def manifest(name):
    path=here/(name+'.json')
    if not path.exists():path.write_bytes(read('https://api.polyhaven.com/files/'+name))
    return json.loads(path.read_text(encoding='utf-8-sig'))
def asset(item):
    url=item['url']
    assert url.startswith('https://dl.polyhaven.org/file/ph-assets/') and item['size']<30000000
    path=here/url.split('/')[-1]
    data=path.read_bytes() if path.exists() else read(url)
    assert len(data)==item['size'] and hashlib.md5(data).hexdigest()==item['md5']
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
