"""Per-route color and normal materials. Keep the original road contact fields."""
from pathlib import Path
import unreal as ue
sim=Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).resolve()
root=sim.parents[1]/'experiments'
assert (sim/'CarSim.uproject').is_file()
recipe=(root/'shag-pond/detail_materials.py').read_text(encoding='utf-8-sig')
scope={}
exec(recipe.split('exec(compile(code')[0],scope)
plants=recipe[recipe.index('mats={}'):recipe.index('for file in sorted')]
road="""
        def alpha(src):
            a=node('Multiply',const_b=1.)
            wire(src,'A',a,'A')
            return a
        put(custom('''
float clay=saturate(V.b);
float ridge=saturate((V.g-.25)*1.85);
float gravel=saturate(4.*V.g);
float mixStone=saturate((.48+.93*(Wide.r-.16)+ridge-.34*clay)*gravel);
float3 base=lerp(A*float3(.74,.84,.95),R*.72,.32);
base=lerp(base,B*.66,mixStone);
base=lerp(base,dot(base,float3(.3,.6,.1)).xxx,.44);
float3 surface=base*lerp(float3(.63,.68,.74),float3(.64,.427,.27),clay);
float tire=1.-.72*saturate(V.r);
float mottling=clamp(.75+1.55*Wide.g,.67,1.28);
return surface*mottling*lerp(.21,1.25,Shade)*tire*(1.+.38*ridge);
''',A=sample(base,1.94),R=sample(rock,1.15),B=sample(coarse,2.52),Wide=sample(base,.28),V=vc,Shade=alpha(vc)),'BASE_COLOR')
        put(custom('''float3 n=lerp(A,B,.45*saturate(4.*V.g));
return normalize(float3((n.xy+.39*R.xy)*(1.41-.42*V.b-.42*V.r),max(.3,n.z)));''',
            A=sample(fineN,1.94,True),B=sample(stoneN,2.52,True),R=sample(rockN,1.15,True),V=vc),'NORMAL')
"""
for tag,extent,center in [('Loop',768,'-200000.,0.,2000.'),('Morton',4864,'0.,3000000.,48500.')]:
    code=scope['code']
    if tag=='Loop':
        code=code[:code.index("        a,b,macro=")]+road+code[code.index("    if name=='M_Bank':"):]
    code=code.replace("work/'shag-review/Cover.tga','Cover'",f"work/'forest-lab/{tag}.tga','{tag}Shade'")
    code=code.replace('0.,3000000.,32000.',center).replace('q/1536.',f'q/{extent}.')
    code=code.replace('float3(.006,.008,.01)','float3(.014,.018,.021)')
    code=code.replace('float3(.196,.202,.205)','float3(.26,.29,.28)')
    code=code.replace('float3(.156,.177,.21)','float3(.18,.20,.225)')
    # At long stations the half-precision procedural mesh UVs snap consecutive
    # road rows together. Derive the texture coordinates per pixel in metres.
    # Retain the original vertex fields for wheel paths and wear.
    uv="    if scale!=1: wire(node('TextureCoordinate',u_tiling=scale,v_tiling=scale),'',s,'UVs')"
    assert code.count(uv)==1
    projected="""    if name in ('M_Track','M_Bank') and t!=cover:
        rate=(.005 if name=='M_Track' and ROUTE_IS_STAGE else .0025)*scale
        coord=custom('return float3((Pos.xy-float2(OFFSET_XY))*'+str(rate)+',0.);',Pos=node('WorldPosition'))
        mask=node('ComponentMask',r=True,g=True)
        wire(coord,'',mask,'')
        wire(mask,'',s,'UVs')
    elif scale!=1: wire(node('TextureCoordinate',u_tiling=scale,v_tiling=scale),'',s,'UVs')"""
    code=code.replace(uv,projected.replace('ROUTE_IS_STAGE',str(tag=='Morton')).replace('OFFSET_XY',center.rsplit(',',1)[0]))
    if tag=='Morton':
        code=code.replace('float3(.014,.018,.021)','float3(.031,.039,.042)')
    for role in ['Track','Bank','Sprays','Wood','Fir','Hardwood']:
        code=code.replace('M_'+role,'M_'+tag+role)
    code+=plants.replace("name='M_'+key","name='M_"+tag+"'+key")
    exec(compile(code,tag,'exec'),{})
