"""Build the camera-only sensor material used by IR optics and night-vision goggles."""
import unreal

NAME = "M_InfraredView"
# The visible scene supplies daylight detail. The surface response supplies a passive image in darkness.
# IR emitters are evaluated on the visible surface in camera-relative centimetres.
CODE = """
    float aperture = 1.;
    if (BinocularMask > .5)
    {
        float2 p = GetViewportUV(Parameters) - .5;
        p.x *= View.ViewSizeAndInvSize.x / View.ViewSizeAndInvSize.y;
        float radius = length(float2((abs(p.x)-.085)/.29, p.y/.37));
        aperture = 1. - smoothstep(.955, 1., radius);
    }
    float3 luma = float3(.2126, .7152, .0722);
    float visible = saturate(dot(Scene.rgb, luma));
    float albedo = sqrt(saturate(dot(Surface.rgb, luma)));
    float distanceCm = length(ViewPosition);
    if (distanceCm >= 36000.) return aperture * visible * Tint.rgb;
    float geometry = 1 - smoothstep(16000, 36000, distanceCm);
    float3 n = Normal.rgb;
    float form = .5 + .5 * dot(n, float3(.36, -.48, .80));
    float passive = geometry * (.08 + .42*albedo) * (.44 + .56*saturate(form));
    float signal = max(visible, passive);
    float3 offsets[2] = {ViewPosition - FloodOrigin.xyz, ViewPosition - SpotOrigin.xyz};
    float3 axes[2] = {FloodAxis.xyz, SpotAxis.xyz};
    [unroll] for (int i = 0; i < 2; ++i)
    {
        float dist = max(1., length(offsets[i]));
        float3 ray = offsets[i] / dist;
        float axial = dot(ray, axes[i]);
        // A disabled emitter has a zero axis, which is outside either cone.
        float cone = i == 0 ? smoothstep(.905, .980, axial) : smoothstep(.99991, .999975, axial);
        float reach = i == 0 ? 3200. : 4500.;
        float response = (.20 + .80 * albedo) * (.30 + .70*saturate(dot(n, -ray)));
        float illumination = cone * response * (1. - smoothstep(0., reach, dist));
        signal += (1. - signal) * illumination * (i == 0 ? .68 : .92);
    }
    return aperture * saturate(signal) * Tint.rgb;
"""


def prepare(package):
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    path = package + "/" + NAME
    material = assets.load_asset(path) if assets.does_asset_exist(path) else None
    if material and assets.get_metadata_tag(material, "InfraredViewRevision") == "2":
        return
    if not material:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            NAME, package, unreal.Material, unreal.MaterialFactoryNew())
    lib = unreal.MaterialEditingLibrary
    lib.delete_all_material_expressions(material)
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)

    def expr(kind):
        return lib.create_material_expression(material, kind)

    def link(source, output, target, pin):
        if not lib.connect_material_expressions(source, output, target, pin):
            raise RuntimeError(f"Could not wire {NAME} input {pin}")

    inputs = {}
    for key, texture in (("Scene", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0),
                         ("Surface", unreal.SceneTextureId.PPI_BASE_COLOR),
                         ("Normal", unreal.SceneTextureId.PPI_WORLD_NORMAL)):
        sample = expr(unreal.MaterialExpressionSceneTexture)
        sample.set_editor_property("scene_texture_id", texture)
        inputs[key] = sample
    relative = expr(unreal.MaterialExpressionSubtract)
    link(expr(unreal.MaterialExpressionWorldPosition), "", relative, "A")
    link(expr(unreal.MaterialExpressionCameraPositionWS), "", relative, "B")
    inputs["ViewPosition"] = relative
    for key in ("FloodOrigin", "FloodAxis", "SpotOrigin", "SpotAxis", "Tint"):
        param = expr(unreal.MaterialExpressionVectorParameter)
        param.set_editor_property("parameter_name", key)
        param.set_editor_property("default_value", unreal.LinearColor(1,1,1,1) if key == "Tint" else unreal.LinearColor(0,0,0,0))
        inputs[key] = param
    mask = expr(unreal.MaterialExpressionScalarParameter)
    mask.set_editor_property("parameter_name", "BinocularMask")
    inputs["BinocularMask"] = mask
    shader = expr(unreal.MaterialExpressionCustom)
    pins = []
    for key in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    shader.set_editor_property("inputs", pins)
    shader.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    shader.set_editor_property("code", CODE)
    for key, source in inputs.items():
        link(source, "", shader, key)
    if not lib.connect_material_property(shader, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Could not connect infrared view output")
    lib.recompile_material(material)
    assets.set_metadata_tag(material, "InfraredViewRevision", "2")
    if not assets.save_loaded_asset(material):
        raise RuntimeError("Could not save infrared view material")
