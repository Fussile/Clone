"""Bake Crossroads ground and vegetation into ordinary Landscape and World Partition assets."""
from collections import defaultdict
import hashlib
import math
from pathlib import Path

import unreal

from fab_biomes import FOREST, alders, catalog, forest_meshes, grass_types, plant_banks, surface_maps
from faction_sites import layouts as settlement_layouts, site_extent
from regional_water import place_water
from meadow_turf import build_turf
from weather_art import climate_node
from regional_relief import write_relief
from waterfall_art import kite_stone
from biome_layout import Clearances, Cover, Surface, forage, scatter, stand_spacing


PACKAGE = "/Game/Art/Crossroads/World/Biomes"
NAMES = ("Fern","Shrub","Weeds","Boulder","Stones","FirSapling")
COLORS = ("Meadow","DryPlain","CityLawn","Forest","Rock")
NORMALS = ("Meadow","Rock","DryPlain","Forest")


def ground_material(plan, mask_path, habitat_path, source, import_asset, west, north):
    assets=unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    editing=unreal.MaterialEditingLibrary
    def load_mask(path):
        mask=import_asset(path,PACKAGE,unreal.Texture2D,refresh_if_source_changed=True)
        mask.set_editor_property("srgb",False)
        mask.set_editor_property("compression_settings",unreal.TextureCompressionSettings.TC_MASKS)
        mask.set_editor_property("address_x",unreal.TextureAddress.TA_CLAMP)
        mask.set_editor_property("address_y",unreal.TextureAddress.TA_CLAMP)
        if not assets.save_loaded_asset(mask):
            raise RuntimeError(f"Could not save {path}")
        return mask
    mask=load_mask(mask_path)
    habitat=load_mask(habitat_path)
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
    for layer,pattern in (("Rock","rock|cliff|stone|fels"),("Meadow","grass|meadow")):
        scans[layer]=surface_maps("/Game/STF",pattern,stf)

    # Landscape proxies can compile immediately on any edit to their assigned graph.
    # Build a separate graph and publish it through a stable instance only when complete.
    recipe = hashlib.sha256(Path(__file__).read_bytes())
    recipe.update(repr((plan["size_m"],plan["downtown_xy_m"],round(west,3),round(north,3))).encode())
    textures = {"zones":mask,"habitat":habitat,**colors,
                **{name+"_Normal":tex for name,tex in normal_maps.items()}}
    for layer,maps in scans.items():
        textures.update({layer+"_"+role:tex for role,tex in maps.items()})
    for name,tex in sorted(textures.items()):
        properties = tuple(str(tex.get_editor_property(p)) for p in ("virtual_texture_streaming","compression_settings","srgb"))
        recipe.update(repr((name,tex.get_path_name(),properties)).encode())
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
    bindings["Turf"]=(sample(habitat,map_uv,sampler.SAMPLERTYPE_MASKS,-620),"R")
    # UVs are in metres. World projection keeps the texture scale independent of the 5 km Landscape.
    repeats={"Meadow":4,"DryPlain":4,"Rock":5,"Forest":2.5,"CityLawn":1.4}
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
        float3 soil = lerp(Meadow, DryPlain, smoothstep(.045,.55,steep));
        soil = lerp(soil,Forest,Zones.g);
        soil = lerp(soil,CityLawn,City);
        float grain=saturate(dot(Meadow,float3(.21,.72,.07))*2.);
        soil = lerp(soil,float3(.081,.126,.035)*(.64+.74*grain),.72*Turf);
        soil = lerp(soil,Rock,steep);
        float2 delta=abs(P.xy-Eye.xy);
        float local=1.-smoothstep(3000.,3600.,max(delta.x,delta.y));
        float exposure=lerp(1.-Zones.r, LocalSnow, local);
        float cover=exposure*saturate(Climate.z*(1.20-.86*steep));
        return lerp(soil,float3(.76,.82,.87)*(.96+.04*grain),cover);
    """
    normal_code="""
        float steep = saturate((Exposure*255-32)/223);
        float3 n = lerp(Meadow,DryPlain,smoothstep(.045,.55,steep));
        n = lerp(n,Forest,Zones.g);
        n = lerp(n,Meadow,City);
        n = lerp(n,Rock,steep);
        return normalize(n);
    """
    detail_mask=editing.create_material_expression(mat,unreal.MaterialExpressionTextureSampleParameter2D)
    detail_mask.set_editor_property("parameter_name","LocalSnowExposure")
    detail_mask.set_editor_property("texture",unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture"))
    detail_uv=custom("return frac((floor(P.xy/150.)+.5)/128.);",vec.CMOT_FLOAT2,{"P":(basepos,"")},-740,-270)
    connect(detail_uv,"",detail_mask,"UVs")
    bindings["LocalSnow"]=(detail_mask,"R")
    bindings["Eye"]=(editing.create_material_expression(mat,unreal.MaterialExpressionCameraPositionWS),"")
    bindings["P"]=(basepos,"")
    bindings["Climate"]=(climate_node(mat),"")
    color=custom(color_code,vec.CMOT_FLOAT3,bindings,-80,0)
    normal=custom(normal_code,vec.CMOT_FLOAT3,normals,-80,800)
    rough=custom("float slope=saturate((Exposure*255-32)/223); "
                 "float r=lerp(.87,"+("Forest" if "Forest" in surface_rough else ".81")+",Zones.g*(1-City)); "
                 "return lerp(r,"+("Rock" if "Rock" in surface_rough else ".74")+",slope);",
                 vec.CMOT_FLOAT1,{"Zones":(weights,"RGB"),"Exposure":(weights,"A"),"City":(urban,""),**surface_rough},-80,1450)
    for node,prop in ((color,unreal.MaterialProperty.MP_BASE_COLOR),(normal,unreal.MaterialProperty.MP_NORMAL),
                      (rough,unreal.MaterialProperty.MP_ROUGHNESS)):
        if not editing.connect_material_property(node,"",prop):
            raise RuntimeError(f"Could not connect ground material output {prop}")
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


def place_resources(plan,height,clear,meshes,existing,actors,west,north,base_z):
    cls=unreal.load_class(None,"/Script/Survival.SurvivalSupplyCrate")
    old={str(tag):actor for actor in existing for tag in actor.tags if str(tag).startswith("CrossroadsForage_")}
    labels={"Deadwood":"Fallen timber","Geode":"Exposed quartz geode"}
    for i,j,name,x,y,z,yaw,scale in forage(plan,height,clear):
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
        actor.set_editor_property("salvage", unreal.SurvivalSalvage.GEODE if name=="Geode" else unreal.SurvivalSalvage.WOOD)
        actor.set_editor_property("searchable", False)
        actor.set_editor_property("timber_amount", 0)
        actor.set_editor_property("stone_amount",0)
        comp=actor.get_component_by_class(unreal.StaticMeshComponent)
        comp.set_static_mesh(meshes[name])
        comp.set_collision_profile_name("BlockAll")
    for actor in old.values():
        actors.destroy_actor(actor)


def woodland_lighting(actors, existing, position):
    # A saved preview fog lets artists judge the canopy in a lit editor viewport.
    tag=unreal.Name("CrossroadsWeatherFog")
    fog=next((a for a in existing if a.actor_has_tag(tag)),None)
    if fog is None:
        fog=actors.spawn_actor_from_class(unreal.ExponentialHeightFog,position)
        fog.set_editor_property("tags",[tag])
        fog.set_editor_property("is_spatially_loaded",False)
        fog.set_actor_label("Crossroads atmospheric haze")
    comp=fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    comp.set_mobility(unreal.ComponentMobility.MOVABLE)
    comp.set_fog_density(.011)
    comp.set_fog_height_falloff(.16)
    comp.set_volumetric_fog(True)
    comp.set_volumetric_fog_distance(12000.)
    comp.set_volumetric_fog_scattering_distribution(.52)
    for actor in existing:
        if actor.actor_has_tag(unreal.Name("CrossroadsSun")):
            sun=actor.get_component_by_class(unreal.DirectionalLightComponent)
            sun.set_cast_shadows(True)
            sun.set_cast_volumetric_shadow(True)
            sun.set_volumetric_scattering_intensity(1.65)


def place(plan, raw, output, source, import_asset, make_material):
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
    root=next(a for a in existing if isinstance(a,unreal.Landscape))
    origin=root.get_actor_location()
    if abs(west-origin.x)>400 or abs(north-origin.y)>400:
        raise RuntimeError("The loaded Landscape origin does not match the regional grid")
    west,north=origin.x,origin.y
    grading=Clearances(plan)
    delta=output/"regional-relief.r16"
    merged=output/"regional-merged.r16"
    write_relief(delta,plan,grading)
    if not unreal.CrossroadsWorldBake.bake_regional_relief(root,plan["terrain"]["resolution"],str(delta),str(merged)):
        raise RuntimeError("Could not update the regional Landscape edit layer and read the merged terrain")
    height=Surface(merged,plan)
    woodland_lighting(actors,existing,unreal.Vector(0.,0.,origin.z+height(w/2,d/2)*100))
    # Use placed structure bounds so undeveloped portions of a parcel can grow vegetation.
    roofs=[]
    foundations=[]
    for actor in existing:
        tags=[str(t) for t in actor.tags]
        if isinstance(actor,unreal.StaticMeshActor) and any(t.startswith("Crossroads") for t in tags):
            name=actor.get_actor_label().lower()
            outdoor_surface=name in {"runway","terminal apron","runway turnoff","runway threshold and center markings"} or any(
                t.startswith("CrossroadsPavement_") for t in tags) or any(
                x in name for x in ("sidewalk","bridge deck","scavenging route","taxi lane","taxiway",
                                    "runway pavement","runway surface","runway markings","runway asphalt",
                                    "runway strip","turning apron","roof deck","roof slab","flat roof"))
            if outdoor_surface:
                component=actor.static_mesh_component
                if component.get_editor_property("custom_depth_stencil_value") in (0,223):
                    component.modify()
                    component.set_custom_depth_stencil_value(223)
                    if "CrossroadsSnowPavement" not in tags:
                        actor.modify()
                        actor.set_editor_property("tags",[*actor.tags,unreal.Name("CrossroadsSnowPavement")])
        if not any(t.startswith(("CrossroadsRegion_","CrossroadsInfill_","CrossroadsComms_","CrossroadsUtility_")) for t in tags):
            continue
        center,extent=actor.get_actor_bounds(False)
        x,y=(center.x-west)/100,d-(center.y-north)/100
        if min(extent.x,extent.y)<30:
            continue
        yaw=0.
        width,depth=extent.x*.02,extent.y*.02
        if isinstance(actor,unreal.StaticMeshActor):
            mesh=actor.static_mesh_component.static_mesh
            rot=actor.get_actor_rotation()
            if mesh and abs(rot.pitch)<.1 and abs(rot.roll)<.1:
                box=mesh.get_bounding_box()
                scale=actor.get_actor_scale3d()
                width=(box.max.x-box.min.x)*abs(scale.x)*.01
                depth=(box.max.y-box.min.y)*abs(scale.y)*.01
                yaw=rot.yaw
        bounds=(x,y,width,depth,yaw)
        # Elevated canopies and roof pieces also shelter the terrain beneath them.
        if any(word in actor.get_actor_label().lower() for word in ("roof","canopy","hangar","house","warehouse","facade","shell")):
            roofs.append(bounds)
        if center.z-extent.z<=origin.z+100*(height(x,y)+4):
            foundations.append(bounds)
    for profile, _, x, y, patrol in settlement_layouts(plan, height):
        if not patrol:
            half_width, half_depth = site_extent(profile, patrol)
            foundations.append((x, y, 2*half_width, 2*half_depth, 0))
    clear=Clearances(plan,foundations=foundations,roofs=roofs)
    cover=Cover(plan)
    mask=output/"T_CrossroadsBiomes.png"
    mask_size=1024
    habitat=output/"regional-habitat.rgb"
    habitat_path=output/"T_CrossroadsHabitat.png"
    habitat.write_bytes(cover.write_mask(mask,plan,height,clear,size=mask_size,habitat_path=habitat_path))
    grass=grass_types(PACKAGE,make_material)
    material=ground_material(plan,mask,habitat_path,source,import_asset,west,north)
    cover_key=unreal.Name("CrossroadsGroundCover")
    ground_cover=next((a for a in existing if a.actor_has_tag(cover_key)),None)
    if ground_cover is None:
        cls=unreal.load_class(None,"/Script/Survival.SurvivalGroundCover")
        ground_cover=actors.spawn_actor_from_class(cls,origin)
        ground_cover.set_editor_property("tags",[cover_key])
    ground_cover.modify()
    ground_cover.set_actor_location(origin,False,False)
    ground_cover.set_actor_label("Crossroads ground cover")
    ground_cover.set_editor_property("is_spatially_loaded",False)
    near_turf,far_turf=build_turf(PACKAGE)
    ground_cover.set_editor_property("near_turf",near_turf)
    ground_cover.set_editor_property("far_turf",far_turf)
    ground_cover.set_editor_property("extent_cm",unreal.Vector2D(w*100,d*100))
    if not ground_cover.load_habitat_mask(str(habitat),mask_size):
        raise RuntimeError("Could not save the regional ground-cover density map")
    for prop,layer in (("grass","FieldGrass"),("understory","GroundFoliage"),("flowers","MeadowFlowers")):
        ground_cover.set_editor_property(prop,grass.get(layer))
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
        terrain.set_editor_property("use_dynamic_material_instance",True)
        if terrain.get_editor_property("landscape_material")!=material:
            terrain.set_editor_property("landscape_material",material)
    unreal.SystemLibrary.execute_console_command(root,"grass.FlushCache")
    meshes={name:import_asset(source/f"SM_{name}.glb",f"{PACKAGE}/{name}",unreal.StaticMesh,
                              refresh_if_source_changed=True) for name in (*NAMES,"Deadwood","Geode")}
    for name in ("Boulder","Stones","Deadwood","Geode"):
        if not unreal.CrossroadsWorldBake.set_static_mesh_collision(meshes[name]) or not assets.save_loaded_asset(meshes[name]):
            raise RuntimeError(f"Could not save {name} collision")
    meshes["Trunks"]=unreal.load_asset("/Engine/BasicShapes/Cylinder.Cylinder")
    resources=[a for a in existing if any(str(tag).startswith("CrossroadsForage_") for tag in a.tags)]
    hydro_boulder=meshes["Boulder"]
    old_bounds=hydro_boulder.get_bounding_box()
    meshes["Boulder"]=kite_stone(meshes["Boulder"])
    rock_bounds=meshes["Boulder"].get_bounding_box()
    rock_scale=(old_bounds.max.x-old_bounds.min.x)/max(1,rock_bounds.max.x-rock_bounds.min.x)
    shore_material=assets.load_asset("/Game/Art/Crossroads/Surfaces/M_Ground036")
    if not shore_material:
        raise RuntimeError("Missing prepared gravel bank material")
    lakes,rivers=place_water(plan,height,actors,existing,west,north,origin.z,shore_material,hydro_boulder,meshes["Boulder"])
    place_resources(plan,height,clear,meshes,resources,actors,west,north,origin.z)
    alder_variants=alders()
    canopy,edge,saplings,tree_heights,diameters=forest_meshes(meshes,alder_variants)
    spacing,tree_scales=stand_spacing(diameters,tree_heights)
    unreal.log(f"Crossroads forest overstory: {spacing:.1f} m spacing; "+
               ", ".join(f"{n} crown {diameters[n]*tree_scales[n]:.1f} m" for n in canopy))
    fir_bounds=meshes["FirSapling"].get_bounding_box()
    fir_canopy_scale=1500/max(1,fir_bounds.max.z-fir_bounds.min.z)
    understory={}
    if "GroundFoliage" in grass:
        for i,variety in enumerate(grass["GroundFoliage"].get_editor_property("grass_varieties")):
            name=f"ForestFloorPlant{i}"
            meshes[name]=variety.get_editor_property("grass_mesh")
            understory[name]=meshes[name].get_bounding_box().min.z/100
    batches=scatter(plan,height,cover,clear,canopy,edge,saplings,spacing,tree_scales,list(understory))
    tree_heights.update(plant_banks(batches,meshes,lakes,rivers,height,clear,cover,alder_variants))
    trunks=defaultdict(list)
    for (i,j,name),points in batches.items():
        if name in tree_heights and tree_heights[name]>=3:
            trunk_scale=min(1.8,max(.45,tree_heights[name]/13))
            trunks[i,j,"Trunks"].extend((x,y,z,yaw,scale*trunk_scale) for x,y,z,yaw,scale in points)
    batches.update(trunks)
    actor_class=unreal.load_class(None,"/Script/Survival.SurvivalFacade")
    limits={"FirSapling":165,"Boulder":650,"Stones":300,"Shrub":210,"Fern":115,"Weeds":95}
    limits.update({n:145 for n in understory})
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
                if name in understory:
                    z-=understory[name]*size+.015
                if name=="RegionalFirCanopy":
                    size*=fir_canopy_scale
                if name=="Boulder":
                    size*=rock_scale
                    z-=rock_bounds.min.z*size/100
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
            if name in understory:
                component.set_evaluate_world_position_offset(False)
            if name in tree_heights or name in understory or name in {"Shrub","Fern","Weeds"}:
                component.set_custom_depth_stencil_value(221 if name in tree_heights else 222)
            if name in tree_heights:
                component.set_cast_shadow(True)
            distance=limits[name]*100
            component.set_cull_distances(int(distance*.8),distance)
    for actor in [*cells.values(),*duplicates]:
        if not actors.destroy_actor(actor):
            raise RuntimeError("Could not remove an obsolete vegetation batch")
    unreal.log(f"Crossroads: baked {sum(len(v) for k,v in batches.items() if k[2]!='Trunks')} landscape instances.")
