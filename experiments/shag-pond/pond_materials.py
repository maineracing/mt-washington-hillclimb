"""Unreal material recipes shared by the Pond and forest authoring scripts."""
from pathlib import Path
import unreal as ue

# Cover extent in metres and actor origin in centimetres, in shader syntax.
ROUTES = {
    "": (1536, "0.,3000000.,32000."),
    "Loop": (768, "-200000.,0.,2000."),
    "Morton": (4864, "0.,3000000.,48500."),
}


def build(tag="", detailed=False):
    extent, center = ROUTES[tag]
    detailed = detailed or bool(tag)
    bounce = ".18,.20,.225" if tag else ".156,.177,.21"
    tint_gain = ".26,.29,.28" if tag else ".196,.202,.205"
    ambient = { "": ".006,.008,.01", "Loop": ".014,.018,.021", "Morton": ".031,.039,.042" }[tag]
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
    if tag:
        cover=texture(work/'forest-lab'/(tag+'.tga'),tag+'Shade')
    else:
        cover=texture(work/'shag-review/Cover.tga','Cover')
    detail=work/'shag-review/detail'
    if detailed:
        rock=texture(detail/'stony_dirt_path_diff_2k.jpg','PathRock')
        rockN=texture(detail/'stony_dirt_path_nor_gl_2k.jpg','PathRockN',True)

    def node(kind, **props):
        nonlocal y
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
                put(custom('return A*float3('+bounce+');',A=a),'EMISSIVE_COLOR')
            a=canopy_light(a)
        assert mel.connect_material_property(a,out,getattr(ue.MaterialProperty,'MP_'+prop))
    def sample(t,scale=1.,normal=False):
        st=ue.MaterialSamplerType
        s=node('TextureSample',texture=t,sampler_type=st.SAMPLERTYPE_NORMAL if normal else st.SAMPLERTYPE_COLOR)
        # Long roads lose precision in half-float mesh UVs. Project in world space.
        if tag and name in ('M_Track','M_Bank') and t!=cover:
            rate=(.005 if name=='M_Track' and tag=='Morton' else .0025)*scale
            coord=custom('return float3((Pos.xy-float2('+center.rsplit(',',1)[0]+'))*'+str(rate)+',0.);',Pos=node('WorldPosition'))
            mask=node('ComponentMask',r=True,g=True)
            wire(coord,'',mask,'')
            wire(mask,'',s,'UVs')
        elif scale!=1: wire(node('TextureCoordinate',u_tiling=scale,v_tiling=scale),'',s,'UVs')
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
            uv=custom(f"""float3 p=(Pos-float3({center}))*.01;
    float2 q=p.xy-p.z*float2(.50366,1.08011)*"""+projection+f""";
    return float3(q/{extent}.+.5,0);""",Pos=P)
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
        shadow="""float lace=(Grain.g-.17)*.82;
    float shadow=smoothstep(.04,.66,Light.r+(ripple+lace)*min(1.,4.*Light.r));""" if detailed else "float shadow=smoothstep(.05,.70,Light.r+ripple*min(1.,4.*Light.r));"
        gain="float3(1.18,1.095,1.),float3(.46,.575,.695)" if detailed else "float3(1.09,1.045,.99),float3(.46,.55,.64)"
        return custom(f"""float3 p=Pos*.01;
    float ripple=.14*sin(p.x*6.3+p.y*3.4)*sin(p.y*7.83)+.09*cos(14.9*p.x-5.2*p.y);
    {shadow}
    float sky=1.-.35*Over.g-.18*Over.b;
    float3 gain=lerp({gain},shadow);
    return Col*sky*gain;""",Col=albedo,Light=sun,Over=over,Pos=P,**({"Grain":sample(earth,.72)} if detailed else {}))
    for name in ['M_Track','M_Bank','M_Sprays','M_Wood']:
        y=-1300
        asset_name='M_'+tag+name[2:]
        if assets.does_asset_exist(dest+'/'+asset_name):
            mat=assets.load_asset(dest+'/'+asset_name)
            mel.delete_all_material_expressions(mat)
        else:mat=tools.create_asset(asset_name,dest,ue.Material,ue.MaterialFactoryNew())
        vc=node('VertexColor')
        if name=='M_Track' and tag=='Loop':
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
        elif name=='M_Track':
            a,b,macro=sample(base),sample(coarse,1.32),sample(base,.169)
            patch="""float patch=smoothstep(.15,.57,V.g+.42*(Wide.r-.16)+.24*(C.g-.16));
    float3 crust=lerp(C,dot(C,float3(.25,.6,.15)).xxx,.48);
    ground=lerp(ground,crust*float3(.84,.86,.92),.57*patch);
    ground*=clamp(.84+1.52*(C.r-C.b)+.46*(B.g-.16),.73,1.32);
    """ if detailed else ""
            put(custom(f"""
    float loose=saturate(V.g + (Wide.r-.19)*1.05 + (B.r-.25)*.33);
    float3 ground=lerp(A*float3(1.06,1.19,1.37),B*.77,loose);
    {patch}float3 gravel=lerp(ground,dot(ground,float3(.3,.6,.1)).xxx,.57);
    float coarseMask=smoothstep(.14,.55,V.g+.21*(Wide.r-.22));
    float pebble=smoothstep(.12,.39,B.r)*coarseMask;
    gravel*=lerp(.90,1.42,pebble);
    gravel+=float3(.21,.20,.18)*coarseMask*max(0.,B.r-.2);
    float scatter=clamp(.55+Wide.r*1.98,.53,1.57);
    return gravel*scatter*(.095+1.03*V.r)*lerp(float3(.63,.685,.761),float3(.46,.44,.37),V.b);
    """,A=a,B=b,Wide=macro,V=vc,**({"C":sample(rock,.59)} if detailed else {})),'BASE_COLOR')
            extra=" n.xy+=R.xy*(.28+.48*V.g);" if detailed else ""
            strength=".92+1.21" if detailed else ".78+1.06"
            put(custom(f"""float3 n=lerp(A,B,V.g);{extra}
    return normalize(float3(n.xy*({strength}*V.g),max(.3,n.z)));""",A=sample(fineN,1,True),B=sample(stoneN,1.32,True),V=vc,**({"R":sample(rockN,.59,True)} if detailed else {})),'NORMAL')
        if name=='M_Bank':
            edge="G*float3(.48,.53,.53),S*.46,.62" if detailed else "G*float3(.46,.52,.54),S*.38,.57"
            put(custom(f"""
    float3 humus=D*lerp(float3(.49,.53,.32),float3(.26,.55,.14),V.g);
    float3 edge=lerp({edge});
    return lerp(humus,edge,saturate(V.r+(D.r-.15)*.47))*(.41+.65*V.b)*clamp(.64+2.45*W.r,.55,1.35);
    """,D=sample(earth,1.5),G=sample(base,2.),S=sample(rock,1.21) if detailed else sample(coarse,2.64),W=sample(earth,.35),V=vc),'BASE_COLOR')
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
        ue.log('Pond built '+asset_name)

    # Native alpha maps follow the imported UVs. Keep their original silhouettes,
    # darken the understory and vary foliage by tree and absolute canopy height.
    for name,asset in [('M_Fir','T_Boughs'),('M_Hardwood','T_Canopy')]:
        y=-950
        asset_name='M_'+tag+name[2:]
        if assets.does_asset_exist(dest+'/'+asset_name):
            mat=assets.load_asset(dest+'/'+asset_name)
            mel.delete_all_material_expressions(mat)
        else:mat=tools.create_asset(asset_name,dest,ue.Material,ue.MaterialFactoryNew())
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
        elif detailed:
            tint=custom('return T*lerp(float3(.144,.206,.167),float3(.244,.256,.149),Seed);',T=s,Seed=node('PerInstanceRandom'))
        else:
            tint=custom('return T*float3(.195,.225,.172);',T=s)
        put(custom(f"return Tint*float3({tint_gain})+float3({ambient});",Tint=tint),"EMISSIVE_COLOR")
        put(tint,'BASE_COLOR')
        put(node('Constant',r=.86),'ROUGHNESS')
        put(node('Constant',r=.055),'SPECULAR')
        mel.layout_material_expressions(mat)
        mel.recompile_material(mat)
        assets.save_loaded_asset(mat,False)
        ue.log('Pond built '+asset_name)
    if not detailed:
        return
    mats={}
    for key,stem in [('Frond','fern_02'),('Needles','pine_sapling_small_twig'),('Bark','pine_sapling_small_bark')]:
        name='M_'+tag+key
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
    if tag:
        return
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
