"""Winter coating for masked vendor foliage, including distant tree cards."""
import unreal


def prepare(package, climate_node):
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    path = package + "/FoliageFrost"
    mat = (assets.load_asset(path) if assets.does_asset_exist(path) else
           unreal.AssetToolsHelpers.get_asset_tools().create_asset("FoliageFrost", package, unreal.Material, unreal.MaterialFactoryNew()))
    if assets.get_metadata_tag(mat, "CrossroadsFrost") == "1":
        return
    graph = unreal.MaterialEditingLibrary
    graph.delete_all_material_expressions(mat)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_BEFORE_DOF)
    inputs = {}
    for name, kind in (("Scene","PPI_POST_PROCESS_INPUT0"), ("Normal","PPI_WORLD_NORMAL"),
                       ("Albedo","PPI_BASE_COLOR"), ("Tag","PPI_CUSTOM_STENCIL"),
                       ("TaggedDepth","PPI_CUSTOM_DEPTH"), ("Depth","PPI_SCENE_DEPTH")):
        sample = graph.create_material_expression(mat, unreal.MaterialExpressionSceneTexture)
        sample.set_editor_property("scene_texture_id", getattr(unreal.SceneTextureId, kind))
        inputs[name] = sample
    inputs["Climate"] = climate_node(mat)
    inputs["Position"] = graph.create_material_expression(mat, unreal.MaterialExpressionWorldPosition)
    inputs["Eye"] = graph.create_material_expression(mat, unreal.MaterialExpressionCameraPositionWS)
    shade = graph.create_material_expression(mat, unreal.MaterialExpressionCustom)
    pins = []
    for name in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    shade.set_editor_property("inputs", pins)
    shade.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    shade.set_editor_property("code", """
        bool canopy=abs(Tag.r-221.)<.5, grass=abs(Tag.r-222.)<.5, pavement=abs(Tag.r-223.)<.5;
        if ((!canopy && !grass && !pavement) || abs(TaggedDepth.r-Depth.r)>max(2.,Depth.r*.0002)) return Scene.rgb;
        float variation=.5+.26*sin(Position.x*.018+Position.z*.01)+.24*cos(Position.y*.014-Position.z*.027);
        float face=smoothstep(-.28,.73,Normal.z+.27*(variation-.5));
        float coat=Climate.z*(canopy ? .15+.77*face : .66+.25*face)*(.80+.20*variation);
        float3 weights=float3(.2126,.7152,.0722);
        float lighting=dot(Scene.rgb,weights)/max(.075,dot(Albedo.rgb,weights));
        float3 ice=min(lighting*float3(.69,.76,.81),Scene.rgb*6.+dot(Scene.rgb,weights)*3.);
        if (pavement)
        {
            float2 dist=abs(Position.xy-Eye.xy);
            coat=Climate.z*smoothstep(.64,.91,Normal.z)*smoothstep(2000.,3400.,max(dist.x,dist.y));
            ice=lighting*float3(.76,.82,.87);
        }
        return lerp(Scene.rgb,max(Scene.rgb,ice),saturate(coat));
    """)
    for name, node in inputs.items():
        if not graph.connect_material_expressions(node, "", shade, name):
            raise RuntimeError("Could not wire frost input " + name)
    if not graph.connect_material_property(shade, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Could not connect foliage frost output")
    graph.recompile_material(mat)
    assets.set_metadata_tag(mat, "CrossroadsFrost", "1")
    if not assets.save_loaded_asset(mat):
        raise RuntimeError("Could not save foliage frost material")
