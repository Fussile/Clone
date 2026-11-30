"""Bake Crossroads ground and vegetation into ordinary Landscape and World Partition assets."""
from collections import defaultdict
import hashlib
import math
from pathlib import Path

import unreal

from fab_biomes import FOREST, catalog, forest_meshes, grass_types, plant_banks, surface_maps
from regional_water import place_water
from biome_layout import Clearances, Cover, Surface, forage, scatter


PACKAGE = "/Game/Art/Crossroads/World/Biomes"
NAMES = ("Fern","Shrub","Weeds","Boulder","Stones","FirSapling")
COLORS = ("Meadow","Sand","DryPlain","CityLawn","Forest","Snow","Rock")
NORMALS = ("Meadow","Sand","Snow","Rock","DryPlain","Forest")


def ground_material(plan, mask_path, grass_mask_path, grass, source, import_asset, west, north):
    assets=unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    editing=unreal.MaterialEditingLibrary
    masks=[]
    for filename in (mask_path,grass_mask_path):
        tex=import_asset(filename,PACKAGE,unreal.Texture2D,refresh_if_source_changed=True)
        tex.set_editor_property("srgb",False)
        tex.set_editor_property("compression_settings",unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("address_x",unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y",unreal.TextureAddress.TA_CLAMP)
        if not assets.save_loaded_asset(tex):
            raise RuntimeError(f"Could not save {filename}")
        masks.append(tex)
    mask,grass_mask=masks
    colors={name:import_asset(source/f"T_{name}.jpg",PACKAGE,unreal.Texture2D,refresh_if_source_changed=True)
            for name in COLORS}
    normal_maps={}
    for name in NORMALS:
        tex=import_asset(source/f"T_{name}_Normal.jpg",PACKAGE,unreal.Texture2D,refresh_if_source_changed=True)
        tex.set_editor_property("compression_settings",unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb",False)
        if not assets.save_loaded_asset(tex):
            raise RuntimeError(f"Could not save {name} normal map")
        normal_maps[name]=tex
    scans={"Forest":surface_maps(FOREST)}
    stf=catalog("/Game/STF","Texture2D")
    if not stf:
        unreal.log_warning("Crossroads: Landscape Pro textures unavailable in /Game/STF; using regional terrain.")
    for layer,pattern in (("Rock","rock|cliff|stone|fels"),("Meadow","grass|meadow"),
                          ("Snow","snow"),("Sand","sand|desert")):
        scans[layer]=surface_maps("/Game/STF",pattern,stf)

    # Landscape proxies can compile immediately on any edit to their assigned graph.
    # Build a separate graph and publish it through a stable instance only when complete.
    recipe = hashlib.sha256(Path(__file__).read_bytes())
    recipe.update(repr((plan["size_m"],plan["downtown_xy_m"],round(west,3),round(north,3))).encode())
    textures = {"zones":mask,"density":grass_mask,**colors,
                **{name+"_Normal":tex for name,tex in normal_maps.items()}}
    for layer,maps in scans.items():
        textures.update({layer+"_"+role:tex for role,tex in maps.items()})
    for name,tex in sorted(textures.items()):
        properties = tuple(str(tex.get_editor_property(p)) for p in ("virtual_texture_streaming","compression_settings","srgb"))
        recipe.update(repr((name,tex.get_path_name(),properties)).encode())
    for name,asset in sorted(grass.items()):
        recipe.update(repr((name,asset.get_path_name())).encode())
    revision = recipe.hexdigest()
    instance_name = "MI_CrossroadsGround"
    instance_path = PACKAGE+"/"+instance_name
    instance = assets.load_asset(instance_path) if assets.does_asset_exist(instance_path) else None
    if instance:
        parent = instance.get_editor_property("parent")
        if parent and assets.get_metadata_tag(parent,"CrossroadsGroundRecipe") == revision:
            if not assets.save_loaded_asset(instance):
                raise RuntimeError("Could not save the regional ground material instance")
            return instance

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    _,name = tools.create_unique_asset_name(PACKAGE+"/M_CrossroadsGround_"+revision[:12],"")
    mat = tools.create_asset(name,PACKAGE,unreal.Material,unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError("Could not create the regional ground material")

    def connect(node, output, target, pin):
        if not editing.connect_material_expressions(node,output,target,pin):
            raise RuntimeError(f"Could not connect {pin} in the regional ground material")

    def custom(code, kind, bindings, x,y):
        node=editing.create_material_expression(mat,unreal.MaterialExpressionCustom,x,y)
        inputs=[]
        for name in bindings:
            pin=unreal.CustomInput()
            pin.set_editor_property("input_name",unreal.Name(name))
            inputs.append(pin)
        node.set_editor_property("inputs",inputs)
        node.set_editor_property("output_type",kind)
        node.set_editor_property("code",code)
        for name,(value,output) in bindings.items():
            connect(value,output,node,name)
        return node

    vec=unreal.CustomMaterialOutputType
    basepos=editing.create_material_expression(mat,unreal.MaterialExpressionWorldPosition,-1450,0)
    w,d=plan["size_m"];cx,cy=plan["downtown_xy_m"]
    map_uv=custom(f"return (P.xy-float2({west:.3f},{north:.3f}))/float2({w*100.}, {d*100.});",
                  vec.CMOT_FLOAT2,{"P":(basepos,"")},-1200,0)
    def sample(texture,uv,kind,y):
        node=editing.create_material_expression(mat,unreal.MaterialExpressionTextureSample,-520,y)
        node.set_editor_property("texture",texture)
        virtual = texture.get_editor_property("virtual_texture_streaming")
        if virtual:
            kind = {sampler.SAMPLERTYPE_COLOR:sampler.SAMPLERTYPE_VIRTUAL_COLOR,
                    sampler.SAMPLERTYPE_NORMAL:sampler.SAMPLERTYPE_VIRTUAL_NORMAL,
                    sampler.SAMPLERTYPE_LINEAR_COLOR:sampler.SAMPLERTYPE_VIRTUAL_LINEAR_COLOR,
                    sampler.SAMPLERTYPE_MASKS:sampler.SAMPLERTYPE_VIRTUAL_MASKS,
                    sampler.SAMPLERTYPE_LINEAR_GRAYSCALE:sampler.SAMPLERTYPE_VIRTUAL_LINEAR_GRAYSCALE}[kind]
        node.set_editor_property("sampler_type",kind)
        if not virtual and kind != unreal.MaterialSamplerType.SAMPLERTYPE_MASKS:
            node.set_editor_property("sampler_source",unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
        connect(uv,"",node,"UVs")
        return node

    sampler=unreal.MaterialSamplerType
    weights=sample(mask,map_uv,sampler.SAMPLERTYPE_MASKS,-320)
    urban=custom(f"float2 m=float2(UV.x*{w}., (1-UV.y)*{d}.); "
                 f"return 1-smoothstep(.68,1.25,length((m-float2({cx:.1f},{cy:.1f}))/float2(790.,610.)));",
                 vec.CMOT_FLOAT1,{"UV":(map_uv,"")},-850,-400)
    bindings={"Zones":(weights,"RGB"),"Exposure":(weights,"A"),"City":(urban,"")}
    normals=dict(bindings)
    # UVs are in metres. World projection keeps the texture scale independent of the 5 km Landscape.
    repeats={"Meadow":4,"DryPlain":4,"Sand":5,"Snow":4,"Rock":5,"Forest":2.5,"CityLawn":1.4}
    broad_uv=custom("return float2(dot(P.xy,float2(.8,.6)),dot(P.xy,float2(-.6,.8)))/2250.;",
                    vec.CMOT_FLOAT2,{"P":(basepos,"")},-1100,-600)
    surface_rough={}
    for idx,name in enumerate(COLORS):
        uv=custom(f"return P.xy/{repeats[name]*100:.1f};",vec.CMOT_FLOAT2,{"P":(basepos,"")},-1000,idx*210)
        texture=colors[name]
        scan=scans.get(name,{})
        detail=sample(scan.get("color") or texture,uv,sampler.SAMPLERTYPE_COLOR,idx*210)
        broad=sample(scan.get("color") or texture,broad_uv,sampler.SAMPLERTYPE_COLOR,idx*210+90)
        bindings[name]=(custom("return Detail*(.85+.3*saturate(dot(Broad,float3(.21,.72,.07))*2));",vec.CMOT_FLOAT3,
                               {"Detail":(detail,"RGB"),"Broad":(broad,"RGB")},-320,idx*210),"")
        if name in NORMALS:
            texture=normal_maps[name]
            normals[name]=(sample(scan.get("normal") or texture,uv,sampler.SAMPLERTYPE_NORMAL,1650+idx*200),"RGB")
        if name in ("Forest","Rock") and ("rough" in scan or "packed" in scan):
            packed="rough" not in scan
            tex=scan["packed" if packed else "rough"]
            compression=tex.get_editor_property("compression_settings")
            kind=(sampler.SAMPLERTYPE_MASKS if compression==unreal.TextureCompressionSettings.TC_MASKS
                  else sampler.SAMPLERTYPE_LINEAR_GRAYSCALE if compression==unreal.TextureCompressionSettings.TC_GRAYSCALE and not tex.get_editor_property("srgb")
                  else sampler.SAMPLERTYPE_COLOR if tex.get_editor_property("srgb") else sampler.SAMPLERTYPE_LINEAR_COLOR)
            surface_rough[name]=(sample(tex,uv,kind,2900+idx*120),"G" if packed else "R")
    color_code="""
        float steep = saturate((Exposure*255-32)/223);
        float3 soil = lerp(Meadow, DryPlain, smoothstep(0,.65,Zones.r));
        soil = lerp(soil,Sand,smoothstep(.59,.98,Zones.r));
        soil = lerp(soil,Forest,Zones.g);
        soil = lerp(soil,CityLawn,City);
        soil = lerp(soil,Rock,steep);
        return lerp(soil,Snow,Zones.b*(1-.82*steep));
    """
    normal_code="""
        float steep = saturate((Exposure*255-32)/223);
        float3 n = lerp(Meadow,DryPlain,smoothstep(0,.65,Zones.r));
        n = lerp(n,Sand,smoothstep(.59,.98,Zones.r));
        n = lerp(n,Forest,Zones.g);
        n = lerp(n,Meadow,City);
        n = lerp(n,Rock,steep);
        return normalize(lerp(n,Snow,Zones.b*(1-.82*steep)));
    """
    color=custom(color_code,vec.CMOT_FLOAT3,bindings,-80,0)
    normal=custom(normal_code,vec.CMOT_FLOAT3,normals,-80,800)
    rough=custom("float slope=saturate((Exposure*255-32)/223); "
                 "float r=lerp(.87,"+("Forest" if "Forest" in surface_rough else ".81")+",Zones.g*(1-City)); "
                 "return lerp(lerp(r,"+("Rock" if "Rock" in surface_rough else ".74")+",slope),.92,Zones.b*(1-.82*slope));",
                 vec.CMOT_FLOAT1,{"Zones":(weights,"RGB"),"Exposure":(weights,"A"),"City":(urban,""),**surface_rough},-80,1450)
    for node,prop in ((color,unreal.MaterialProperty.MP_BASE_COLOR),(normal,unreal.MaterialProperty.MP_NORMAL),
                      (rough,unreal.MaterialProperty.MP_ROUGHNESS)):
        if not editing.connect_material_property(node,"",prop):
            raise RuntimeError(f"Could not connect ground material output {prop}")
    density=sample(grass_mask,map_uv,sampler.SAMPLERTYPE_MASKS,3400)
    layer_weights={"FieldGrass":(density,"R")}
    masks={"GroundFoliage":"Density*(.20+.80*Zones.g)*(1-Zones.r)*(1-Zones.b)",
           "MeadowFlowers":"Density*(1-Zones.g)*(1-Zones.r)*(1-Zones.b)*smoothstep(.12,.72,sin(P.x/1470.)*cos(P.y/2160.))"}
    for layer,expression in masks.items():
        if layer in grass:
            inputs={"Density":(density,"R"),"Zones":(weights,"RGB")}
            if layer=="MeadowFlowers":
                inputs["P"]=(basepos,"")
            weight=custom("return "+expression+";",vec.CMOT_FLOAT1,inputs,-120,3400+len(inputs)*150)
            layer_weights[layer]=(weight,"")
    grass_output=editing.create_material_expression(mat,unreal.MaterialExpressionLandscapeGrassOutput)
    pins=[]
    for layer,grass_asset in grass.items():
        pin=unreal.GrassInput()
        pin.set_editor_property("name",layer)
        pin.set_editor_property("grass_type",grass_asset)
        pins.append(pin)
    grass_output.set_editor_property("grass_types",pins)
    for layer in grass:
        node,output=layer_weights[layer]
        connect(node,output,grass_output,layer)
    editing.recompile_material(mat)
    assets.set_metadata_tag(mat,"CrossroadsGroundRecipe",revision)
    if not assets.save_loaded_asset(mat):
        raise RuntimeError("Could not save the regional ground material")
    if not instance:
        instance = tools.create_asset(instance_name,PACKAGE,unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
    if not instance:
        raise RuntimeError("Could not create the regional ground material instance")
    editing.set_material_instance_parent(instance,mat)
    editing.update_material_instance(instance)
    if not assets.save_loaded_asset(instance):
        raise RuntimeError("Could not save the regional ground material instance")
    return instance


def place_resources(plan,height,cover,clear,meshes,existing,actors,west,north,base_z):
    cls=unreal.load_class(None,"/Script/Survival.SurvivalSupplyCrate")
    old={str(tag):actor for actor in existing for tag in actor.tags if str(tag).startswith("CrossroadsForage_")}
    labels={"Deadwood":"Fallen timber","Saguaro":"Dry cactus ribs","Geode":"Exposed quartz geode"}
    for i,j,name,x,y,z,yaw,scale in forage(plan,height,cover,clear):
        key=f"CrossroadsForage_{i}_{j}_{'stone' if name=='Geode' else 'wood'}"
        at=unreal.Vector(west+x*100,north+(plan["size_m"][1]-y)*100,base_z+100*z)
        actor=old.pop(key,None)
        if actor is None:
            actor=actors.spawn_actor_from_class(cls,at)
            actor.set_editor_property("tags",[unreal.Name(key)])
        actor.modify()
        actor.set_actor_label(labels[name])
        actor.set_actor_location_and_rotation(at,unreal.Rotator(yaw=yaw),False,False)
        actor.set_actor_scale3d(unreal.Vector(scale,scale,scale))
        actor.set_editor_property("loot_name",labels[name])
        actor.set_editor_property("timber_amount",{"Saguaro":4,"Deadwood":8,"Geode":0}[name])
        actor.set_editor_property("stone_amount",6 if name=="Geode" else 0)
        comp=actor.get_component_by_class(unreal.StaticMeshComponent)
        comp.set_static_mesh(meshes[name])
        comp.set_collision_profile_name("BlockAll")
    for actor in old.values():
        actors.destroy_actor(actor)


def place(plan, raw, output, source, import_asset, make_material):
    height=Surface(raw,plan)
    cover=Cover(plan)
    mask=output/"T_CrossroadsBiomes.png"
    clear=Clearances(plan)
    grass_mask=output/"T_CrossroadsGrassDensity.png"
    cover.write_mask(mask,plan,height,grass_mask,clear)
    actors=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    assets=unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    existing=actors.get_all_level_actors()
    landscapes=[a for a in existing if isinstance(a,unreal.LandscapeProxy)]
    bounds=[a.get_actor_bounds(False) for a in landscapes]
    west=min(p.x-e.x for p,e in bounds)
    north=min(p.y-e.y for p,e in bounds)
    east=max(p.x+e.x for p,e in bounds)
    south=max(p.y+e.y for p,e in bounds)
    w,d=plan["size_m"]
    if abs(east-west-w*100)>400 or abs(south-north-d*100)>400:
        raise RuntimeError("The landscape bounds are incomplete for the biome bake.")
    grass=grass_types(PACKAGE,make_material)
    material=ground_material(plan,mask,grass_mask,grass,source,import_asset,west,north)
    turf=unreal.load_asset(PACKAGE+"/T_CityLawn")
    make_material("/Game/Art/Crossroads/World","M_Region_grass",
                  [(turf,unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,"RGB",unreal.MaterialProperty.MP_BASE_COLOR)],
                  world_repeat_cm=140,scalars=[(.87,unreal.MaterialProperty.MP_ROUGHNESS)])
    prefix="CrossroadsVegetation_"
    cells={}
    duplicates=[]
    for actor in existing:
        key=next((str(tag) for tag in actor.tags if str(tag).startswith(prefix)),None)
        if key in cells:
            duplicates.append(actor)
        elif key:
            cells[key]=actor
    for terrain in landscapes:
        if terrain.get_editor_property("landscape_material")!=material:
            terrain.set_editor_property("landscape_material",material)
    root=next(a for a in existing if isinstance(a,unreal.Landscape))
    origin=root.get_actor_location()
    meshes={name:import_asset(source/f"SM_{name}.glb",f"{PACKAGE}/{name}",unreal.StaticMesh,
                              refresh_if_source_changed=True) for name in (*NAMES,"Deadwood","Saguaro","Geode")}
    for name in ("Boulder","Stones","Deadwood","Saguaro","Geode"):
        if not unreal.CrossroadsWorldBake.set_static_mesh_collision(meshes[name]) or not assets.save_loaded_asset(meshes[name]):
            raise RuntimeError(f"Could not save {name} collision")
    meshes["Trunks"]=unreal.load_asset("/Engine/BasicShapes/Cylinder.Cylinder")
    resources=[a for a in existing if any(str(tag).startswith("CrossroadsForage_") for tag in a.tags)]
    lakes,rivers=place_water(plan,height,actors,existing,west,north,origin.z,material,meshes["Boulder"])
    place_resources(plan,height,cover,clear,meshes,resources,actors,west,north,origin.z)
    canopy,edge,saplings,tree_heights=forest_meshes(meshes)
    fir_bounds=meshes["FirSapling"].get_bounding_box()
    fir_canopy_scale=900/max(1,fir_bounds.max.z-fir_bounds.min.z)
    batches=scatter(plan,height,cover,clear,canopy,edge,saplings,"GroundFoliage" in grass)
    tree_heights.update(plant_banks(batches,meshes,lakes,rivers,height,clear,cover))
    trunks=defaultdict(list)
    for (i,j,name),points in batches.items():
        if name in tree_heights and tree_heights[name]>=3:
            trunk_scale=min(1.8,max(.45,tree_heights[name]/13))
            trunks[i,j,"Trunks"].extend((x,y,z,yaw,scale*trunk_scale) for x,y,z,yaw,scale in points)
    batches.update(trunks)
    actor_class=unreal.load_class(None,"/Script/Survival.SurvivalFacade")
    limits={"FirSapling":165,"Boulder":650,"Stones":300,"Shrub":210,"Fern":115,"Weeds":95}
    limits.update({n:900 if h>=6 else 230 for n,h in tree_heights.items()})
    for (i,j,name),points in sorted(batches.items()):
        key=f"{prefix}{i}_{j}_{name}"
        # World Partition assigns an actor to a cell by its bounds. Local instance positions
        # keep the actor and its geometry together when a client streams a district.
        bx,by=i*256,j*256
        position=unreal.Vector(west+bx*100,north+(d-by)*100,origin.z)
        actor=cells.pop(key,None)
        if actor is None:
            actor=actors.spawn_actor_from_class(actor_class,position)
            if not actor:
                raise RuntimeError(f"Could not stamp {key}")
            actor.set_editor_property("tags",[unreal.Name(key)])
            actor.set_actor_label(f"{name} ({i}, {j})")
        else:
            actor.set_actor_location(position,False,False)
        transforms=[]
        for x,y,z,yaw,size in points:
            if name=="Trunks":
                scale=unreal.Vector(.36*size,.36*size,3.2*size)
                z+=1.6*size
            else:
                if name=="RegionalFirCanopy":
                    size*=fir_canopy_scale
                scale=unreal.Vector(size,size,size)
                if name in {"Boulder","Stones"}:
                    z-=.11*size
            at=unreal.Vector((x-bx)*100,(by-y)*100,z*100)
            transforms.append(unreal.Transform(at,unreal.Rotator(yaw=yaw),scale))
        actor.set_static_instances(meshes[name],transforms)
        component=actor.get_component_by_class(unreal.InstancedStaticMeshComponent)
        if component.get_instance_count()!=len(transforms):
            raise RuntimeError(f"Incomplete vegetation batch {key}")
        component.set_collision_profile_name("BlockAll" if name in {"Boulder","Stones","Trunks"} else "NoCollision")
        if name=="Trunks":
            component.set_visibility(False)
            component.set_editor_property("cast_shadow",False)
        else:
            distance=limits[name]*100
            component.set_cull_distances(int(distance*.8),distance)
    for actor in [*cells.values(),*duplicates]:
        if not actors.destroy_actor(actor):
            raise RuntimeError("Could not remove an obsolete vegetation batch")
    unreal.log(f"Crossroads: baked {sum(len(v) for k,v in batches.items() if k[2]!='Trunks')} landscape instances.")
