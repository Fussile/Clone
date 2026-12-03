"""Build a small peripheral blur for the player's ADS camera."""
import unreal


def prepare(package):
    name = "M_AimFocus"
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if assets.does_asset_exist(package + "/" + name):
        return
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, package, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    mat.set_editor_property("blendable_priority", 10)
    lib = unreal.MaterialEditingLibrary
    def expr(kind):
        return lib.create_material_expression(mat, kind)
    scene = expr(unreal.MaterialExpressionSceneTexture)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    amount = expr(unreal.MaterialExpressionScalarParameter)
    amount.set_editor_property("parameter_name", "Aim")
    shader = expr(unreal.MaterialExpressionCustom)
    pins = []
    for key in ("Center", "Texel", "Aim"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    shader.set_editor_property("inputs", pins)
    shader.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    shader.set_editor_property("code", """
        float2 uv = GetDefaultSceneTextureUV(Parameters, 14);
        float edge = smoothstep(.18, .64, length(GetViewportUV(Parameters) - .5));
        float2 stepUV = Texel * 1.5;
        float3 sum = 0;
        [unroll] for (int i=0; i<4; ++i) {
            float2 dir = float2((i & 1) ? 1 : -1, (i & 2) ? 1 : -1);
            sum += SceneTextureLookup(ClampSceneTextureUV(uv + dir*stepUV, 14), 14, false).rgb;
        }
        return lerp(Center.rgb, sum * .25, .55 * Aim * edge);
    """)
    for node, output, pin in ((scene, "Color", "Center"), (scene, "InvSize", "Texel"), (amount, "", "Aim")):
        if not lib.connect_material_expressions(node, output, shader, pin):
            raise RuntimeError("Could not wire ADS focus input "+pin)
    if not lib.connect_material_property(shader, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Could not wire ADS focus output")
    lib.recompile_material(mat)
    if not assets.save_loaded_asset(mat):
        raise RuntimeError("Could not save ADS focus material")
