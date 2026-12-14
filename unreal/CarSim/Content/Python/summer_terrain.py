"""Rebuild the three summer hill-climb materials from installed project textures."""
import unreal as ue

ROOT = '/Game/VehicleLab/HillClimb'
edit = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary


def ground_detail(mat, texture, frequency):
    world = edit.create_material_expression(mat, ue.MaterialExpressionWorldPosition)
    xy = edit.create_material_expression(mat, ue.MaterialExpressionComponentMask)
    xy.set_editor_property('r', True)
    xy.set_editor_property('g', True)
    edit.connect_material_expressions(world, '', xy, '')
    uv = edit.create_material_expression(mat, ue.MaterialExpressionMultiply)
    uv.set_editor_property('const_b', frequency)
    edit.connect_material_expressions(xy, '', uv, 'A')
    detail = edit.create_material_expression(mat, ue.MaterialExpressionTextureSample)
    detail.set_editor_property('texture', texture)
    edit.connect_material_expressions(uv, '', detail, 'UVs')
    return detail


def build_terrain(mat, name, texture=None):
    backdrop = assets.load_asset('/Game/VehicleLab/Scenery/T_BackdropColor')
    if name != 'Horizon' and (not texture or not backdrop):
        raise RuntimeError('Missing terrain textures for ' + name)
    edit.delete_all_material_expressions(mat)
    if name == 'Horizon':
        node = edit.create_material_expression(mat, ue.MaterialExpressionConstant3Vector)
        node.set_editor_property('constant', ue.LinearColor(.034, .057, .025, 1))
        mat.set_editor_property('two_sided', True)
    else:
        node = edit.create_material_expression(mat, ue.MaterialExpressionTextureSample)
        node.set_editor_property('texture', texture)
        detail = ground_detail(mat, backdrop, .0016)
        contrast = edit.create_material_expression(mat, ue.MaterialExpressionMultiply)
        contrast.set_editor_property('const_b', 3.)
        edit.connect_material_expressions(detail, 'G', contrast, 'A')
        bias = edit.create_material_expression(mat, ue.MaterialExpressionAdd)
        bias.set_editor_property('const_b', .22)
        edit.connect_material_expressions(contrast, '', bias, 'A')
        base = edit.create_material_expression(mat, ue.MaterialExpressionMultiply)
        edit.connect_material_expressions(node, '', base, 'A')
        edit.connect_material_expressions(bias, '', base, 'B')
        # Compress bright alpine rock and grass together so sunlit slopes
        # retain the summer aerial colours as the ground detail mips out.
        gain = edit.create_material_expression(mat, ue.MaterialExpressionMultiply)
        gain.set_editor_property('const_b', 2.8)
        edit.connect_material_expressions(node, 'G', gain, 'A')
        scale = edit.create_material_expression(mat, ue.MaterialExpressionAdd)
        scale.set_editor_property('const_b', 1.)
        edit.connect_material_expressions(gain, '', scale, 'A')
        node = edit.create_material_expression(mat, ue.MaterialExpressionDivide)
        edit.connect_material_expressions(base, '', node, 'A')
        edit.connect_material_expressions(scale, '', node, 'B')
    # The canopy and broken ground scatter light even at grazing angles.
    spec = edit.create_material_expression(mat, ue.MaterialExpressionConstant)
    spec.set_editor_property('r', .09)
    edit.connect_material_property(spec, '', ue.MaterialProperty.MP_SPECULAR)
    edit.connect_material_property(node, '', ue.MaterialProperty.MP_BASE_COLOR)
    rough = edit.create_material_expression(mat, ue.MaterialExpressionConstant)
    rough.set_editor_property('r', .93)
    edit.connect_material_property(rough, '', ue.MaterialProperty.MP_ROUGHNESS)
    edit.recompile_material(mat)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError('Could not save ' + name)
    return mat


def rebuild():
    for name in ('Region', 'Highlands', 'Horizon'):
        mat = assets.load_asset(ROOT + '/M_' + name)
        if not mat:
            raise RuntimeError('Install the full project content before rebuilding terrain.')
        texture = None if name == 'Horizon' else assets.load_asset(ROOT + '/T_' + name)
        build_terrain(mat, name, texture)
        ue.log('Updated summer terrain ' + name)


if __name__ == '__main__':
    rebuild()
