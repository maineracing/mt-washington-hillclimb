"""Apply only to the optional scenery after materials.py and detail_meshes.py."""
from pathlib import Path
import unreal as ue
base=Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).resolve().parents[1]/'experiments/shag-pond/materials.py'
code=base.read_text(encoding='utf-8-sig')
def change(old,new):
    global code
    if code.count(old)!=1: raise ValueError(old)
    code=code.replace(old,new)
change("def node(kind", """detail=work/'shag-review/detail'
rock=texture(detail/'stony_dirt_path_diff_2k.jpg','PathRock')
rockN=texture(detail/'stony_dirt_path_nor_gl_2k.jpg','PathRockN',True)
def node(kind""")
change('float3 gravel=lerp(ground',"""float patch=smoothstep(.15,.57,V.g+.42*(Wide.r-.16)+.24*(C.g-.16));
float3 crust=lerp(C,dot(C,float3(.25,.6,.15)).xxx,.48);
ground=lerp(ground,crust*float3(.84,.86,.92),.57*patch);
ground*=clamp(.84+1.52*(C.r-C.b)+.46*(B.g-.16),.73,1.32);
float3 gravel=lerp(ground""")
change('A=a,B=b,Wide=macro,V=vc','A=a,B=b,Wide=macro,V=vc,C=sample(rock,.59)')
change('float3 n=lerp(A,B,V.g);','float3 n=lerp(A,B,V.g); n.xy+=R.xy*(.28+.48*V.g);')
change('B=sample(stoneN,1.32,True),V=vc','B=sample(stoneN,1.32,True),V=vc,R=sample(rockN,.59,True)')
change('(.78+1.06*V.g)','(.92+1.21*V.g)')
change('float3 edge=lerp(G*float3(.46,.52,.54),S*.38,.57);','float3 edge=lerp(G*float3(.48,.53,.53),S*.46,.62);')
change('S=sample(coarse,2.64)','S=sample(rock,1.21)')
change('float shadow=smoothstep(.05,.70,Light.r+ripple*min(1.,4.*Light.r));',"""float lace=(Grain.g-.17)*.82;
float shadow=smoothstep(.04,.66,Light.r+(ripple+lace)*min(1.,4.*Light.r));""")
change('Over=over,Pos=P)','Over=over,Pos=P,Grain=sample(earth,.72))')
change('float3(1.09,1.045,.99),float3(.46,.55,.64)','float3(1.18,1.095,1.),float3(.46,.575,.695)')
change('return T*float3(.195,.225,.172);\',T=s)',"return T*lerp(float3(.144,.206,.167),float3(.244,.256,.149),Seed);',T=s,Seed=node('PerInstanceRandom'))")
exec(compile(code,str(base),'exec'))
mats={}
for key,stem in [('Frond','fern_02'),('Needles','pine_sapling_small_twig'),('Bark','pine_sapling_small_bark')]:
    name='M_'+key
    path=dest+'/'+name
    leaf=key!='Bark'
    y=-900
    if assets.does_asset_exist(path):
        mat=assets.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:mat=tools.create_asset(name,dest,ue.Material,ue.MaterialFactoryNew())
    mat.set_editor_property('used_with_instanced_static_meshes',True)
    diffuse=sample(texture(detail/(stem+('_diff_2k.jpg' if leaf else '_diff_1k.jpg')),key+'RGB'))
    if leaf:
        mat.set_editor_property('two_sided',True)
        mat.set_editor_property('blend_mode',ue.BlendMode.BLEND_MASKED)
        mat.set_editor_property('opacity_mask_clip_value',.245)
        opacity=sample(texture(detail/(stem+'_alpha_2k.png'),key+'Mask'))
        put(opacity,'OPACITY_MASK','R')
        mat.set_editor_property('tangent_space_normal',False)
        put(node('Constant3Vector',constant=ue.LinearColor(0.,0.,1.,1.)),'NORMAL')
    hue=custom('return T*lerp(float3(.39,.53,.52),float3(.78,.78,.52),Seed);',T=diffuse,Seed=node('PerInstanceRandom'))
    put(hue,'BASE_COLOR')
    put(custom('return T*float3(.135,.159,.18);',T=hue),'EMISSIVE_COLOR')
    put(node('Constant',r=.8),'ROUGHNESS')
    put(node('Constant',r=.09),'SPECULAR')
    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat,False)
    mats[key]=mat
for file in sorted(detail.glob('SM_*.fbx')):
    path=dest+'/'+file.stem
    if not assets.does_asset_exist(path):
        task=ue.AssetImportTask()
        task.filename=str(file)
        task.destination_path=dest
        task.destination_name=file.stem
        task.automated=True
        task.save=True
        opts=ue.FbxImportUI()
        opts.set_editor_property('import_materials',False)
        opts.set_editor_property('import_textures',False)
        opts.set_editor_property('import_as_skeletal',False)
        opts.static_mesh_import_data.set_editor_property('auto_generate_collision',False)
        opts.static_mesh_import_data.set_editor_property('generate_lightmap_u_vs',False)
        task.options=opts
        tools.import_asset_tasks([task])
    mesh=assets.load_asset(path)
    assert mesh, path
    slots=mesh.get_editor_property('static_materials')
    ue.log('Forest mesh '+str((file.name,mesh.get_bounds().box_extent,[str(s.material_slot_name) for s in slots])))
    for i,slot in enumerate(slots):
        key='Frond' if 'Fern' in file.stem else ('Bark' if 'bark' in str(slot.material_slot_name).lower() else 'Needles')
        mesh.set_material(i,mats[key])
    assets.save_loaded_asset(mesh,False)
