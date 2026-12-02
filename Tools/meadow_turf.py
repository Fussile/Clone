"""Shared meadow blade meshes. Dimensions are centimetres; UV.y runs from root to tip."""
import hashlib
from weather_art import climate_node
import math
from pathlib import Path
import random


def blades(detailed):
    # Each square spans one placement cell. Several blades share each growing point.
    rng = random.Random(3927 if detailed else 8302)
    extent, cells, siblings = (75., 8, 3) if detailed else (150., 9, 2)
    vertices, uvs, indices = [], [], []
    for j in range(cells):
        for i in range(cells):
            x = extent*((i+rng.random())/cells-.5)
            y = extent*((j+rng.random())/cells-.5)
            growth = rng.uniform(.75,1.25)
            azimuth = rng.random()*math.tau
            for blade in range(siblings):
                angle = azimuth + math.tau*blade/siblings + rng.uniform(-.4,.4)
                c,s = math.cos(angle),math.sin(angle)
                h = growth*rng.uniform(12.,27.)
                width = rng.uniform(.35,.74) if detailed else rng.uniform(1.1,1.9)
                lean = h*rng.uniform(.18,.65)
                tone = rng.uniform(.06,.94)
                k = len(vertices)
                def vertex(side, forward, z, value):
                    vertices.append((x+c*forward-s*side,y+s*forward+c*side,h*z))
                    uvs.append((value,z))
                vertex(-width,0.,0.,tone)
                vertex(width,0.,0.,tone)
                if detailed:
                    vertex(-width*.78,lean*.22,.55,tone)
                    vertex(0.,lean*.22+width*.48,.57,min(1.,tone+.12))
                    vertex(width*.78,lean*.22,.55,tone)
                    vertex(0.,lean,1.,tone)
                    faces = (0,2,3,0,3,1,1,3,4,2,5,3,3,5,4)
                else:
                    vertex(0.,lean,1.,tone)
                    faces = (0,2,1)
                indices.extend(k+n for n in faces)
    return vertices,uvs,indices


def build_turf(package):
    import unreal
    assets=unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    revision=hashlib.sha256(Path(__file__).read_bytes()).hexdigest()[:10]
    name="M_MeadowBlades_"+revision
    path=package+"/"+name
    mat=assets.load_asset(path) if assets.does_asset_exist(path) else None
    if not mat:
        lib=unreal.MaterialEditingLibrary
        mat=unreal.AssetToolsHelpers.get_asset_tools().create_asset(name,package,unreal.Material,unreal.MaterialFactoryNew())
        mat.set_editor_property("two_sided",True)
        mat.set_editor_property("shading_model",unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
        uv=lib.create_material_expression(mat,unreal.MaterialExpressionTextureCoordinate)
        pos=lib.create_material_expression(mat,unreal.MaterialExpressionWorldPosition)
        time=lib.create_material_expression(mat,unreal.MaterialExpressionTime)
        def expression(code, bindings):
            node=lib.create_material_expression(mat,unreal.MaterialExpressionCustom)
            pins=[]
            for label,value in bindings:
                pin=unreal.CustomInput()
                pin.set_editor_property("input_name",unreal.Name(label))
                pins.append(pin)
            node.set_editor_property("inputs",pins)
            node.set_editor_property("output_type",unreal.CustomMaterialOutputType.CMOT_FLOAT3)
            node.set_editor_property("code",code)
            for label,value in bindings:
                if not lib.connect_material_expressions(value,"",node,label):
                    raise RuntimeError("Could not connect grass material input "+label)
            return node
        pigment="""
            float patch=.5+.25*sin(P.x*.0023+P.y*.0011)+.25*cos(P.y*.006-P.x*.002);
            float3 tip=lerp(float3(.075,.15,.036),float3(.235,.272,.071),saturate(.55*patch+.45*UV.x));
            float3 blade=lerp(float3(.026,.050,.013),tip,sqrt(saturate(UV.y)));
        """
        climate=climate_node(mat)
        channels=unreal.MaterialProperty
        frost="float frost=saturate(Climate.z*(.67+.31*UV.y)*(.90+.18*patch));"
        inputs=[("P",pos),("UV",uv),("Climate",climate)]
        color=expression(pigment+frost+"return lerp(blade,float3(.66,.73,.79),frost);",inputs)
        transmission=expression(pigment+frost+"return lerp(tip,float3(.60,.67,.73),frost)*(.20+.55*UV.y);",inputs)
        wind=expression("""float w=sin(dot(P.xy,float2(.004,.002))-T*2.1)
                     +.32*sin(P.y*.016-T*3.7);
                  float2 gust=Climate.xy*(.80+.20*w);
                  return float3(float2(2.1,.95)*w+gust*13.,-length(gust)*4.)*UV.y*UV.y;""",
               [("P",pos),("UV",uv),("T",time),("Climate",climate)])
        if not lib.connect_material_property(color,"",channels.MP_BASE_COLOR) or not unreal.CrossroadsWorldBake.connect_blade_lighting(transmission,wind):
            raise RuntimeError("Could not connect meadow blade lighting")
        rough=lib.create_material_expression(mat,unreal.MaterialExpressionConstant)
        rough.set_editor_property("r",.81)
        if not lib.connect_material_property(rough,"",channels.MP_ROUGHNESS):
            raise RuntimeError("Could not connect blade roughness")
        lib.set_material_usage(mat,unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
        lib.recompile_material(mat)
        if not assets.save_loaded_asset(mat):
            raise RuntimeError("Could not save meadow blade material")
    meshes=[]
    for detailed,label in ((True,"Near"),(False,"Far")):
        path=package+"/SM_MeadowSward"+label+"_"+revision
        mesh=assets.load_asset(path) if assets.does_asset_exist(path) else None
        if not mesh:
            points,uvs,indices=blades(detailed)
            mesh=unreal.CrossroadsWorldBake.create_road_mesh(path,[unreal.Vector(*p) for p in points],
                        [unreal.Vector2D(*p) for p in uvs],indices,mat)
            if not mesh or not assets.save_loaded_asset(mesh):
                raise RuntimeError("Could not save "+path)
        meshes.append(mesh)
    return meshes
