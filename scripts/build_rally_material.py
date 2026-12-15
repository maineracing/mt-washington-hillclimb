"""Build the optional Mini Rally surface in Unreal Editor after rally_gravel.mjs."""
from pathlib import Path
import unreal as ue

mel = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
dest = "/Game/VehicleLab/MiniRally"
source = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_saved_dir())) / "RallyGravel"
if not assets.does_directory_exist(dest):
    assets.make_directory(dest)


def texture(name, normal=False):
    task = ue.AssetImportTask()
    task.filename = str(source / (name + ".tga"))
    task.destination_path = dest
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    asset = assets.load_asset(dest + "/" + name)
    assert asset, name
    mode = ue.TextureCompressionSettings
    asset.set_editor_property("compression_settings", mode.TC_NORMALMAP if normal else mode.TC_MASKS)
    asset.set_editor_property("srgb", False)
    assets.save_loaded_asset(asset)
    return asset


aggregate = texture("T_RallyAggregate")
slope = texture("T_RallySlope", True)
name = "M_RallyRoad"
if assets.does_asset_exist(dest + "/" + name):
    mat = assets.load_asset(dest + "/" + name)
    mel.delete_all_material_expressions(mat)
else:
    mat = tools.create_asset(name, dest, ue.Material, ue.MaterialFactoryNew())
assert mat


def node(cls, x, y, **properties):
    obj = mel.create_material_expression(mat, cls, x, y)
    for k, value in properties.items():
        obj.set_editor_property(k, value)
    return obj


def wire(src, output, target, pin):
    if not mel.connect_material_expressions(src, output, target, pin):
        raise RuntimeError(f"Cannot wire {output} to {pin}")


def result(obj, prop):
    assert mel.connect_material_property(obj, "", prop)


def formula(code, y, **sources):
    inputs = []
    for tag in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", tag)
        inputs.append(pin)
    obj = node(ue.MaterialExpressionCustom, -410, y, code=code, inputs=inputs,
               output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3)
    for tag, (src, out) in sources.items():
        wire(src, out, obj, tag)
    return obj


sampler = ue.MaterialSamplerType
chips = node(ue.MaterialExpressionTextureSample, -1000, -760, texture=aggregate,
             sampler_type=sampler.SAMPLERTYPE_MASKS)
patch = node(ue.MaterialExpressionTextureSample, -1000, -415, texture=aggregate,
             sampler_type=sampler.SAMPLERTYPE_MASKS)
uv = node(ue.MaterialExpressionTextureCoordinate, -1320, -415, u_tiling=.193, v_tiling=.193)
wire(uv, "", patch, "UVs")
norm = node(ue.MaterialExpressionTextureSample, -1000, 340, texture=slope,
            sampler_type=sampler.SAMPLERTYPE_NORMAL)
vc = node(ue.MaterialExpressionVertexColor, -1000, -40)
# Vertex channels encode tire coverage, relative loose gravel, soil and
# low-frequency shading. The two world-aligned scales obscure tile repeats.
color = formula("""
float soil = Road.b;
float cut = Road.r;
float bank = saturate((Road.g - 0.25) * 1.75);
float loose = saturate(4 * Road.g);
float stoneMask = smoothstep(0.10, 0.57, Grains.b);
float grain = lerp(0.45, Grains.r, stoneMask);
float lumps = saturate(0.66 * Patch + 0.34 * Broad);
float scatter = saturate((0.89 - 0.63 * soil + 0.65 * (lumps - 0.5)) * loose + bank);
float3 fine = lerp(float3(0.182,0.128,0.079),float3(0.118,0.061,0.031),soil);
fine *= (0.50 + 1.02 * Grains.g) * (0.68 + 0.62 * lumps);
float3 chip = lerp(float3(0.142,0.129,0.112),float3(0.117,0.089,0.061),soil);
chip *= 0.17 + 1.68 * grain + 1.0 * grain * grain;
float3 albedo = lerp(fine,chip,scatter * stoneMask);
albedo *= (0.58 + 0.84 * Broad) * (0.70 + 0.60 * Patch);
albedo *= lerp(0.39,1.17,Shade);
albedo *= 1 - 0.78 * cut;
albedo *= 1 + 0.30 * bank;
return albedo;
""", -740, Grains=(chips, "RGB"), Broad=(chips, "A"), Patch=(patch, "A"),
                Road=(vc, ""), Shade=(vc, "A"))
normal = formula("""
float gain = lerp(0.28,1.25,saturate(3.5 * Road.g)) * (1 - 0.44 * Road.b)
           + saturate((Road.g-0.25)*2) * 0.68;
return normalize(float3(Slope.xy * gain, max(0.24, Slope.z)));
""", 180, Slope=(norm, "RGB"), Road=(vc, ""))
prop = ue.MaterialProperty
result(color, prop.MP_BASE_COLOR)
result(normal, prop.MP_NORMAL)
result(node(ue.MaterialExpressionConstant, -410, -260, r=.94), prop.MP_ROUGHNESS)
result(node(ue.MaterialExpressionConstant, -410, -130, r=.16), prop.MP_SPECULAR)
mel.recompile_material(mat)
assert assets.save_loaded_asset(mat, False)
ue.log("Rally material generated successfully")
