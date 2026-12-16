"""Run in UE's PythonScript commandlet in a local content authoring copy."""
from pathlib import Path
import unreal as ue
project=Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).resolve()
assert (project/'CarSim.uproject').is_file()
work=Path.home()/'VehicleLabExperiments/local'
src=work/'textures'
dest='/Game/Pond'
mel=ue.MaterialEditingLibrary
assets=ue.EditorAssetLibrary
tools=ue.AssetToolsHelpers.get_asset_tools()
if not assets.does_directory_exist(dest): assets.make_directory(dest)
def texture(file,name,normal=False):
    path=dest+'/'+name
    if not assets.does_asset_exist(path):
        task=ue.AssetImportTask()
        task.filename=str(file)
        task.destination_path=dest
        task.destination_name=name
        task.automated=True
        task.save=True
        tools.import_asset_tasks([task])
        tex=assets.load_asset(task.imported_object_paths[0])
        if tex.get_name()!=name:
            assert assets.rename_loaded_asset(tex,path)
    tex=assets.load_asset(path)
    assert tex, name
    if normal:
        tex.set_editor_property('compression_settings',ue.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property('srgb',False)
        tex.set_editor_property('flip_green_channel',True)
    assets.save_loaded_asset(tex)
    return tex
base=texture(src/'gravel.jpg','Fine')
coarse=texture(src/'aggregate.jpg','Stone')
earth=texture(src/'duff.jpg','Duff')
fineN=texture(src/'gravel-normal.jpg','FineN',True)
stoneN=texture(src/'aggregate-normal.jpg','StoneN',True)
atlas=texture(work/'shag-review/Sprays.tga','Sprays')
cover=texture(work/'shag-review/Cover.tga','Cover')
def node(kind, **props):
    global y
    y+=205
    obj=mel.create_material_expression(mat,getattr(ue,'MaterialExpression'+kind),-1200,y)
    for k,v in props.items():obj.set_editor_property(k,v)
    return obj
def wire(a,out,b,pin): assert mel.connect_material_expressions(a,out,b,pin),pin
def put(a,prop,out=''):
    if prop=='BASE_COLOR':
        # Diffuse bounce for the unlit side of the banks and wheel paths in this
        # non-GI project. Drive it from the same aggregate and leaf litter maps.
        if name in ('M_Track','M_Bank','M_Wood'):
            put(custom('return A*float3(.156,.177,.21);',A=a),'EMISSIVE_COLOR')
        a=canopy_light(a)
    assert mel.connect_material_property(a,out,getattr(ue.MaterialProperty,'MP_'+prop))
def sample(t,scale=1.,normal=False):
    st=ue.MaterialSamplerType
    s=node('TextureSample',texture=t,sampler_type=st.SAMPLERTYPE_NORMAL if normal else st.SAMPLERTYPE_COLOR)
    if scale!=1: wire(node('TextureCoordinate',u_tiling=scale,v_tiling=scale),'',s,'UVs')
    return s
def custom(code,**args):
    pins=[]
    for key in args:
        pin=ue.CustomInput()
        pin.set_editor_property('input_name',key)
        pins.append(pin)
    c=node('Custom',inputs=pins,code=code,output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3)
    for key,inp in args.items():wire(inp,'RGB' if isinstance(inp,ue.MaterialExpressionTextureSample) else '',c,key)
    return c
def canopy_light(albedo):
    # Position is the same in gameplay and the film cameras. Project down the
    # fixed sun vector into the cover map. Keep direct lighting and car shadows.
    P=node('WorldPosition')
    def lookup(projection):
        uv=custom("""float3 p=(Pos-float3(0.,3000000.,32000.))*.01;
float2 q=p.xy-p.z*float2(.50366,1.08011)*"""+projection+""";
return float3(q/1536.+.5,0);""",Pos=P)
        mask=node('ComponentMask',r=True,g=True)
        wire(uv,'',mask,'')
        t=sample(cover)
        wire(mask,'',t,'UVs')
        return t
    sun=lookup('1.')
    over=lookup('0.')
    if name in ('M_Fir','M_Hardwood'):
        return custom("""float depth=max(0.,(C.z-Pos.z)*.002);
float3 tint=lerp(float3(.56,.64,.69),float3(.245,.29,.36),saturate(depth));
float open=1.-smoothstep(.07,.9,Light.r);
return Col*(tint+float3(.34,.31,.24)*open);""",Col=albedo,C=node('ObjectPositionWS'),Pos=P,Light=sun)
    return custom("""float3 p=Pos*.01;
float ripple=.14*sin(p.x*6.3+p.y*3.4)*sin(p.y*7.83)+.09*cos(14.9*p.x-5.2*p.y);
float shadow=smoothstep(.05,.70,Light.r+ripple*min(1.,4.*Light.r));
float sky=1.-.35*Over.g-.18*Over.b;
float3 gain=lerp(float3(1.09,1.045,.99),float3(.46,.55,.64),shadow);
return Col*sky*gain;""",Col=albedo,Light=sun,Over=over,Pos=P)
for name in ['M_Track','M_Bank','M_Sprays','M_Wood']:
    y=-1300
    if assets.does_asset_exist(dest+'/'+name):
        mat=assets.load_asset(dest+'/'+name)
        mel.delete_all_material_expressions(mat)
    else:mat=tools.create_asset(name,dest,ue.Material,ue.MaterialFactoryNew())
    vc=node('VertexColor')
    if name=='M_Track':
        a,b,macro=sample(base),sample(coarse,1.32),sample(base,.169)
        put(custom("""
float loose=saturate(V.g + (Wide.r-.19)*1.05 + (B.r-.25)*.33);
float3 ground=lerp(A*float3(1.06,1.19,1.37),B*.77,loose);
float3 gravel=lerp(ground,dot(ground,float3(.3,.6,.1)).xxx,.57);
float coarseMask=smoothstep(.14,.55,V.g+.21*(Wide.r-.22));
float pebble=smoothstep(.12,.39,B.r)*coarseMask;
gravel*=lerp(.90,1.42,pebble);
gravel+=float3(.21,.20,.18)*coarseMask*max(0.,B.r-.2);
float scatter=clamp(.55+Wide.r*1.98,.53,1.57);
return gravel*scatter*(.095+1.03*V.r)*lerp(float3(.63,.685,.761),float3(.46,.44,.37),V.b);
""",A=a,B=b,Wide=macro,V=vc),'BASE_COLOR')
        put(custom("""float3 n=lerp(A,B,V.g);
return normalize(float3(n.xy*(.78+1.06*V.g),max(.3,n.z)));""",A=sample(fineN,1,True),B=sample(stoneN,1.32,True),V=vc),'NORMAL')
    if name=='M_Bank':
        put(custom("""
float3 humus=D*lerp(float3(.49,.53,.32),float3(.26,.55,.14),V.g);
float3 edge=lerp(G*float3(.46,.52,.54),S*.38,.57);
return lerp(humus,edge,saturate(V.r+(D.r-.15)*.47))*(.41+.65*V.b)*clamp(.64+2.45*W.r,.55,1.35);
""",D=sample(earth,1.5),G=sample(base,2.),S=sample(coarse,2.64),W=sample(earth,.35),V=vc),'BASE_COLOR')
        put(sample(stoneN,2.64,True),'NORMAL','RGB')
    if name=='M_Sprays':
        mat.set_editor_property('two_sided',True)
        mat.set_editor_property('blend_mode',ue.BlendMode.BLEND_MASKED)
        mat.set_editor_property('opacity_mask_clip_value',.32)
        tex=sample(atlas)
        mat.set_editor_property('tangent_space_normal',False)
        put(node('Constant3Vector',constant=ue.LinearColor(0.,0.,1.,1.)),'NORMAL')
        alpha=node('Multiply')
        wire(tex,'A',alpha,'A')
        edge=custom("""float2 u=frac(UV*2.);
float m=1.-smoothstep(.35,.52,length((u-.5)*float2(1.,.55))+.037*sin(51.*u.y)+.04*cos(26.*u.x));
return (m*m).xxx;""",UV=node('TextureCoordinate'))
        wire(edge,'',alpha,'B')
        put(alpha,'OPACITY_MASK')
        put(custom('return V*(.12+.87*T);',V=vc,T=tex),'BASE_COLOR')
        put(custom('return V*(.075+.23*T)+float3(.009,.011,.014);',V=vc,T=tex),'EMISSIVE_COLOR')
    if name=='M_Wood':
        put(custom('return V*(.31+2.25*T.r);',V=vc,T=sample(earth)),'BASE_COLOR')
    put(node('Constant',r=.91),'ROUGHNESS')
    put(node('Constant',r=.11),'SPECULAR')
    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat,False)
    ue.log('Pond built '+name)

# Native alpha maps follow the imported UVs. Keep their original silhouettes,
# darken the understory and vary foliage by tree and absolute canopy height.
for name,asset in [('M_Fir','T_Boughs'),('M_Hardwood','T_Canopy')]:
    y=-950
    if assets.does_asset_exist(dest+'/'+name):
        mat=assets.load_asset(dest+'/'+name)
        mel.delete_all_material_expressions(mat)
    else:mat=tools.create_asset(name,dest,ue.Material,ue.MaterialFactoryNew())
    mat.set_editor_property('two_sided',True)
    mat.set_editor_property('blend_mode',ue.BlendMode.BLEND_MASKED)
    mat.set_editor_property('opacity_mask_clip_value',.44)
    mat.set_editor_property('used_with_instanced_static_meshes',True)
    s=sample(assets.load_asset('/Game/VehicleLab/HillClimb/'+asset))
    put(s,'OPACITY_MASK','A')
    mat.set_editor_property('tangent_space_normal',False)
    put(node('Constant3Vector',constant=ue.LinearColor(0.,0.,1.,1.)),'NORMAL')
    if asset=='T_Boughs':
        tint=custom("""float3 season=lerp(float3(.201,.264,.261),float3(.323,.31,.223),Seed);
return T*V*season;""",T=s,V=node('VertexColor'),Seed=node('PerInstanceRandom'))
    else:
        tint=custom('return T*float3(.195,.225,.172);',T=s)
    put(custom("return Tint*float3(.196,.202,.205)+float3(.006,.008,.01);",Tint=tint),"EMISSIVE_COLOR")
    put(tint,'BASE_COLOR')
    put(node('Constant',r=.86),'ROUGHNESS')
    put(node('Constant',r=.055),'SPECULAR')
    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    assets.save_loaded_asset(mat,False)
    ue.log('Pond built '+name)
