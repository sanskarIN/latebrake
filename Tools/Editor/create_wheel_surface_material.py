"""Run in the Unreal Editor's Python environment, then restart the editor.

Creates an original, opaque PBR master material. Never edits existing assets.
No licensed textures, external downloads, physical material or collision changes.
"""
ASSET_DIR = '/Game/Latebrake/Materials'
ASSET_NAME = 'M_WheelSurface'
ASSET_PATH = f'{ASSET_DIR}/{ASSET_NAME}'


def create_material(ue):
    assets = ue.EditorAssetLibrary
    if assets.does_asset_exist(ASSET_PATH):
        existing = assets.load_asset(ASSET_PATH)
        if not isinstance(existing, ue.Material):
            raise RuntimeError(f'Existing path is not a Material: {ASSET_PATH}')
        # Do not overwrite a designer's asset. Its parameter and shading
        # compatibility must be reviewed in the Material Editor.
        ue.log_warning(f'{ASSET_PATH} already exists; left unchanged. Verify its four parameter connections.')
        return existing
    if not assets.does_directory_exist(ASSET_DIR):
        if not assets.make_directory(ASSET_DIR):
            raise RuntimeError(f'Cannot create {ASSET_DIR}')
    material = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        ASSET_NAME, ASSET_DIR, ue.Material, ue.MaterialFactoryNew())
    if material is None:
        raise RuntimeError('Material factory failed')
    edit = ue.MaterialEditingLibrary
    # This is a default-lit opaque master, without emissive or alpha tricks.
    material.set_editor_property('blend_mode', ue.BlendMode.BLEND_OPAQUE)
    material.set_editor_property('two_sided', False)
    params = (
        ('Color', ue.MaterialExpressionVectorParameter, ue.LinearColor(0.025, 0.029, 0.034, 1.0), ue.MaterialProperty.MP_BASE_COLOR),
        ('Metallic', ue.MaterialExpressionScalarParameter, 0.0, ue.MaterialProperty.MP_METALLIC),
        ('Roughness', ue.MaterialExpressionScalarParameter, 0.86, ue.MaterialProperty.MP_ROUGHNESS),
        ('Specular', ue.MaterialExpressionScalarParameter, 0.35, ue.MaterialProperty.MP_SPECULAR),
    )
    for index, (name, node_class, default, output) in enumerate(params):
        node = edit.create_material_expression(material, node_class, -450, index * 170)
        if node is None:
            raise RuntimeError(f'Could not create {name}; inspect the unsaved material')
        node.set_editor_property('parameter_name', name)
        node.set_editor_property('default_value', default)
        if not edit.connect_material_property(node, '', output):
            raise RuntimeError(f'Could not connect {name}; inspect the unsaved material')
    edit.recompile_material(material)
    if not assets.save_loaded_asset(material, only_if_is_dirty=False):
        raise RuntimeError('Material was not saved')
    ue.log(f'Created {ASSET_PATH}. Restart editor, verify shading and cook inclusion.')
    return material


if __name__ == '__main__':
    import unreal
    create_material(unreal)
