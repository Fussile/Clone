"""Single Layer Water on the Water plugin's channel-following spline mesh."""
import hashlib
from pathlib import Path

import unreal


def river_material(assets):
    package="/Game/Art/Crossroads/World/Biomes/Channels"
    name="M_CrossroadsChannel_"+hashlib.sha256(Path(__file__).read_bytes()).hexdigest()[:10]
    path=package+"/"+name
    lib=unreal.MaterialEditingLibrary
    mat=assets.load_asset(path) if assets.does_asset_exist(path) else None
    if mat and assets.get_metadata_tag(mat,"CrossroadsChannelComplete")==name:
        return mat
    if mat:
        lib.delete_all_material_expressions(mat)
    else:
        mat=unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name,package,unreal.Material,unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError("Could not create channel water material")
    mat.set_editor_property("shading_model",unreal.MaterialShadingModel.MSM_SINGLE_LAYER_WATER)
    def scalar(value):
        node=lib.create_material_expression(mat,unreal.MaterialExpressionConstant)
        node.set_editor_property("r",value)
        return node
    def color(r,g,b):
        node=lib.create_material_expression(mat,unreal.MaterialExpressionConstant3Vector)
        node.set_editor_property("constant",unreal.LinearColor(r,g,b,1))
        return node
    water=lib.create_material_expression(mat,unreal.MaterialExpressionSingleLayerWaterMaterialOutput)
    # Use reflected pin labels (spaces vary between editor versions).
    values=(color(.0008,.0018,.0016),color(.012,.006,.0045),scalar(.15),color(.96,.98,1.))
    pins=lib.get_material_expression_input_names(water)
    if len(pins)!=len(values):
        raise RuntimeError("Unexpected Single Layer Water output inputs")
    for value,pin in zip(values,pins):
        if not lib.connect_material_expressions(value,"",water,str(pin)):
            raise RuntimeError(f"Could not connect river optical input {pin}")
    wave=lib.create_material_expression(mat,unreal.MaterialExpressionCustom)
    inputs=[]
    for label in ("P","T"):
        pin=unreal.CustomInput()
        pin.set_editor_property("input_name",unreal.Name(label))
        inputs.append(pin)
    wave.set_editor_property("inputs",inputs)
    wave.set_editor_property("output_type",unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    wave.set_editor_property("code","""
        float a=dot(P.xy,float2(.045,.023))-1.7*T;
        float b=dot(P.xy,float2(-.022,.062))+.95*T+.55*sin(a*.5);
        return normalize(float3(.065*cos(a)+.038*sin(b),.075*cos(b)+.032*sin(a),1.));
    """)
    for node,label in ((unreal.MaterialExpressionWorldPosition,"P"),(unreal.MaterialExpressionTime,"T")):
        if not lib.connect_material_expressions(lib.create_material_expression(mat,node),"",wave,label):
            raise RuntimeError("Could not connect channel ripple input "+label)
    prop=unreal.MaterialProperty
    for value,pin in ((color(.014,.032,.023),prop.MP_BASE_COLOR),(scalar(.12),prop.MP_ROUGHNESS),
                      (scalar(.5),prop.MP_SPECULAR),(scalar(.11),prop.MP_OPACITY),(wave,prop.MP_NORMAL)):
        if not lib.connect_material_property(value,"",pin):
            raise RuntimeError(f"Could not connect channel surface property {pin}")
    lib.set_material_usage(mat,unreal.MaterialUsage.MATUSAGE_SPLINE_MESH)
    lib.set_material_usage(mat,unreal.MaterialUsage.MATUSAGE_WATER)
    lib.recompile_material(mat)
    assets.set_metadata_tag(mat,"CrossroadsChannelComplete",name)
    if not assets.save_loaded_asset(mat):
        raise RuntimeError("Could not save channel material")
    return mat
