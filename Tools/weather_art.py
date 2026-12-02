"""Generate the shared landscape weather parameters and lit precipitation cards."""

PACKAGE = "/Game/Art/Crossroads/Weather"
CARDS = {
    "Rain": ((.55, .69, .80), """
        float2 p = UV * 2 - 1;
        float taper = sqrt(saturate(1 - p.y*p.y));
        float body = exp(-7*p.x*p.x / max(.03, taper));
        float bead = exp(-18*p.x*p.x - 55*(p.y-.65)*(p.y-.65));
        return saturate(.62*body*taper*(.6+.4*UV.y) + .32*bead);
    """),
    "Snow": ((.87, .93, 1.), """
        float2 p = UV * 2 - 1;
        float radius = length(p);
        float arms = pow(abs(cos(3*atan2(p.y, p.x+.00001))), 6);
        return saturate((.54+.43*arms-radius)*6) * (.92-.18*radius);
    """),
}


def prepare():
    import unreal

    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    collection_path = PACKAGE + "/Climate"
    collection = (assets.load_asset(collection_path) if assets.does_asset_exist(collection_path)
                  else tools.create_asset("Climate", PACKAGE, unreal.MaterialParameterCollection,
                                          unreal.MaterialParameterCollectionFactoryNew()))
    if "WindSnow" not in {str(p) for p in collection.get_vector_parameter_names()}:
        param = unreal.CollectionVectorParameter()
        param.set_editor_property("parameter_name", "WindSnow")
        param.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
        collection.set_editor_property("vector_parameters", [*collection.get_editor_property("vector_parameters"), param])
        if not assets.save_loaded_asset(collection):
            raise RuntimeError("Could not save climate material parameters")

    lib = unreal.MaterialEditingLibrary
    snow_path = PACKAGE + "/Snowpack"
    snow = (assets.load_asset(snow_path) if assets.does_asset_exist(snow_path)
            else tools.create_asset("Snowpack", PACKAGE, unreal.Material, unreal.MaterialFactoryNew()))
    if assets.get_metadata_tag(snow, "CrossroadsSnowpack") != "1":
        lib.delete_all_material_expressions(snow)
        snow.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        snow.set_editor_property("two_sided", True)
        tint = lib.create_material_expression(snow, unreal.MaterialExpressionConstant3Vector)
        tint.set_editor_property("constant", unreal.LinearColor(.76, .82, .87, 1))
        rough = lib.create_material_expression(snow, unreal.MaterialExpressionConstant)
        rough.set_editor_property("r", .89)
        vertex = lib.create_material_expression(snow, unreal.MaterialExpressionVertexColor)
        uv = lib.create_material_expression(snow, unreal.MaterialExpressionTextureCoordinate)
        mask = lib.create_material_expression(snow, unreal.MaterialExpressionCustom)
        pins = []
        for name in ("Depth", "UV"):
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        mask.set_editor_property("inputs", pins)
        mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        mask.set_editor_property("code", """
            float2 grain=floor(UV*48.);
            float noise=frac(52.9829189*frac(dot(grain,float2(.06711056,.00583715))));
            return step(noise,Depth);
        """)
        if not (lib.connect_material_expressions(vertex, "A", mask, "Depth")
                and lib.connect_material_expressions(uv, "", mask, "UV")
                and lib.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK)
                and lib.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
                and lib.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)):
            raise RuntimeError("Could not wire Snowpack")
        lib.recompile_material(snow)
        assets.set_metadata_tag(snow, "CrossroadsSnowpack", "1")
        if not assets.save_loaded_asset(snow):
            raise RuntimeError("Could not save Snowpack")

    for name, (color, shape) in CARDS.items():
        path = PACKAGE + "/" + name
        mat = (assets.load_asset(path) if assets.does_asset_exist(path)
               else tools.create_asset(name, PACKAGE, unreal.Material, unreal.MaterialFactoryNew()))
        if assets.get_metadata_tag(mat, "CrossroadsPrecipitation") == "1":
            continue
        lib.delete_all_material_expressions(mat)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property("two_sided", True)
        # Volumetric nondirectional lighting lets the same card catch sunlight and flashlights.
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        tint = lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector)
        tint.set_editor_property("constant", unreal.LinearColor(*color, 1))
        uv = lib.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate)
        mask = lib.create_material_expression(mat, unreal.MaterialExpressionCustom)
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", "UV")
        mask.set_editor_property("inputs", [pin])
        mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
        mask.set_editor_property("code", shape)
        if not (lib.connect_material_expressions(uv, "", mask, "UV")
                and lib.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY)
                and lib.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)):
            raise RuntimeError("Could not wire " + name)
        lib.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
        lib.recompile_material(mat)
        assets.set_metadata_tag(mat, "CrossroadsPrecipitation", "1")
        if not assets.save_loaded_asset(mat):
            raise RuntimeError("Could not save " + name)


def climate_node(mat):
    import unreal

    node = unreal.MaterialEditingLibrary.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter)
    node.set_editor_property("collection", unreal.load_asset(PACKAGE + "/Climate"))
    node.set_editor_property("parameter_name", "WindSnow")
    return node
