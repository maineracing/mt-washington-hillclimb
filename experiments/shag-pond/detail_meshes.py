"""Convert hydrated glTF geometry with Blender. No external scripts or scene materials."""
from pathlib import Path
import bpy,json
base=Path.home()/'VehicleLabExperiments/local/shag-review/detail'
for source,tag in [('fern_02','Fern'),('pine_sapling_small','Pine')]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    d=json.loads((base/(source+'_1k.gltf')).read_text())
    for k in ('images','textures','samplers'):d.pop(k,None)
    d['materials']=[{'name':m['name']} for m in d['materials']]
    temp=base/(tag+'.gltf')
    temp.write_text(json.dumps(d))
    bpy.ops.import_scene.gltf(filepath=str(temp),merge_vertices=False)
    for i,o in enumerate(sorted(bpy.context.scene.objects,key=lambda x:x.name)):
        bpy.ops.object.select_all(action='DESELECT')
        o.select_set(True)
        bpy.context.view_layer.objects.active=o
        o.location=(0,0,0)
        o.name='SM_'+tag+str(i)
        if tag=='Pine':
            mod=o.modifiers.new('Near road','DECIMATE')
            mod.ratio=8500/len(o.data.polygons)
            mod.use_collapse_triangulate=True
            bpy.ops.object.modifier_apply(modifier=mod.name)
        print(o.name,len(o.data.polygons),tuple(o.dimensions),[m.name for m in o.data.materials])
        bpy.ops.export_scene.fbx(filepath=str(base/(o.name+'.fbx')),use_selection=True,add_leaf_bones=False,mesh_smooth_type='FACE',use_triangles=True)
