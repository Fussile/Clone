"""Use locally installed Fab packages without baking their vendor assets into the repository."""
import hashlib
import math
import random
import re

import unreal

FOREST = "/Game/Fab/Megascans/Surfaces/Forest_Floor_wgyhdgy"
PACK_FOLDERS = ("BlackAlder","MSPresets","STF",FOREST.removeprefix("/Game/"))


def biome_input_revision(project):
    digest = hashlib.sha256()
    for name in ("fab_biomes.py", "regional_water.py", "watershed.py", "place_biomes.py"):
        digest.update((project/"Tools"/name).read_bytes())
    digest.update((project/"Source/SurvivalWorldEditor/Private/CrossroadsWaterBake.cpp").read_bytes())
    for folder in PACK_FOLDERS:
        for path in sorted((project/"Content"/folder).rglob("*.uasset")):
            stat = path.stat()
            digest.update(f"{path.relative_to(project).as_posix()}:{stat.st_size}:{stat.st_mtime_ns}".encode())
    return digest.hexdigest()


def catalog(folder, kind):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    if not unreal.EditorAssetLibrary.does_directory_exist(folder):
        return []
    registry.scan_paths_synchronous([folder])
    return sorted((a for a in registry.get_assets_by_path(folder,recursive=True)
                   if str(a.asset_class_path.asset_name)==kind), key=lambda a:str(a.package_name))


def surface_maps(folder, pattern=None, textures=None):
    # Select all maps from one scan. Do not accidentally pair a cliff normal with another cliff's color.
    if folder == FOREST:
        path = FOREST+"/High/wgyhdgy_tier_1"
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            instance = unreal.load_asset(path)
            if isinstance(instance,unreal.MaterialInstanceConstant):
                maps = {}
                editing = unreal.MaterialEditingLibrary
                for param in editing.get_texture_parameter_names(instance):
                    token = re.sub("[^a-z0-9]","",str(param).lower())
                    kind = {"albedo":"color","basecolor":"color","diffuse":"color","normal":"normal",
                            "normalmap":"normal","roughness":"rough","ordp":"packed","orm":"packed",
                            "occlusionroughnessdisplacement":"packed"}.get(token)
                    if kind:
                        tex = editing.get_material_instance_texture_parameter_value(instance,param)
                        if isinstance(tex,unreal.Texture2D):
                            maps[kind] = tex
                if "color" in maps and "normal" in maps:
                    unreal.log(f"Crossroads: using Forest Floor material textures from {path}.")
                    return maps
    suffixes = {"color":("basecolor","base_color","albedo","diffuse","color","bc","b","d"),
                "normal":("normalmap","normal","nrm","nor","n"),
                "rough":("roughness","rough","r"),"packed":("ordp","orm","arm")}
    groups = {}
    for asset in (catalog(folder,"Texture2D") if textures is None else textures):
        path = str(asset.package_name).lower()
        if pattern and not re.search(pattern,path):
            continue
        for kind,endings in suffixes.items():
            match = re.search(r"[_-]("+"|".join(endings)+r")(?:[_-](?:[1248]k|tier[_-]?[0123]))?$",path)
            if match:
                groups.setdefault(path[:match.start()],{})[kind] = asset
                break
    matches = [(key,maps) for key,maps in groups.items() if "color" in maps and "normal" in maps]
    if not matches:
        unreal.log_warning(f"Crossroads: no matching color/normal set for {pattern or folder} in {folder}; using regional ground.")
        return {}
    def rank(entry):
        key,maps=entry
        return ("/high/" not in key and "tier_1" not in key, not ("rough" in maps or "packed" in maps),key)
    base,maps = min(matches,key=rank)
    unreal.log(f"Crossroads: using terrain textures {base} ({', '.join(sorted(maps))})")
    return {kind:a.get_asset() for kind,a in maps.items()}


def alders():
    grouped = {}
    for asset in catalog("/Game/BlackAlder","StaticMesh"):
        name = str(asset.asset_name)
        if not name.lower().startswith("sm_") or re.search("billboard|impost[eo]r|proxy|stump|branch|dead|_lod",name,re.I):
            continue
        path = str(asset.package_name).lower()
        if "alder" not in name.lower() and not any(t in path for t in ("forest","field","sapling","seedling")):
            continue
        group = next((t for t in ("seedling","sapling","forest","field") if t in path),"tree")
        if len(grouped.setdefault(group,[]))>=2:
            continue
        mesh = asset.get_asset()
        box = mesh.get_bounding_box()
        height = (box.max.z-box.min.z)/100
        if .25<=height<=45:
            grouped[group].append((mesh,height))
    return [entry for values in grouped.values() for entry in values]


def plant_banks(batches, meshes, lakes, rivers, height, clear, cover):
    variants = alders()
    if not variants:
        unreal.log_warning("Crossroads: BlackAlder static meshes unavailable; keeping regional vegetation.")
        return {}
    names = [f"Alder{i}" for i in range(len(variants))]
    for name,(mesh,_) in zip(names,variants):
        meshes[name]=mesh
    rng = random.Random(49357)
    sizes = dict(zip(names,[v[1] for v in variants]))
    occupied = set()
    def plant(x,y,water_z):
        cell = (int(x//8),int(y//8))
        if cell in occupied or not clear.allows(x,y):
            return
        z = height(x,y)
        dry,_,snow,urban=cover.weights(x,y,z)
        if not water_z-.1 <= z <= water_z+9 or dry>.75 or snow>.8 or urban>.65:
            return
        occupied.add(cell)
        name = rng.choice(names)
        batches[int(x//256),int(y//256),name].append((x,y,z,rng.uniform(-180,180),rng.uniform(.82,1.15)))
    for lake in lakes:
        x,y = lake["center"]
        for p in lake["points"][::2]:
            dx,dy=p[0]-x,p[1]-y
            dist=rng.uniform(10,30)/math.hypot(dx,dy)
            plant(p[0]+dx*dist,p[1]+dy*dist,p[2])
    for river in rivers:
        for a,b in zip(river["points"],river["points"][1:]):
            dx,dy=b[0]-a[0],b[1]-a[1]
            for side in (-1,1):
                if rng.random()>.72:
                    continue
                offset=side*(river["half_width"]+rng.uniform(12,32))/math.hypot(dx,dy)
                plant(a[0]-dy*offset,a[1]+dx*offset,a[2])
    unreal.log(f"Crossroads: placed {len(occupied)} native Black Alder instances using {len(names)} meshes.")
    return sizes


def grass_type(package, make_material):
    """Build a landscape grass type from actual grass clumps in the installed STF pack."""
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    meshes = []
    for asset in catalog("/Game/STF","StaticMesh"):
        path = str(asset.package_name).lower()
        name = str(asset.asset_name).lower()
        if not re.search(r"grass|tuft",path) or re.search(r"ground|terrain|landscape_tile|billboard|_lod|rock|tree|flower|bush",name):
            continue
        mesh = asset.get_asset()
        bounds = mesh.get_bounding_box()
        if 5 < bounds.max.z-bounds.min.z < 160 and max(bounds.max.x-bounds.min.x,bounds.max.y-bounds.min.y)<500:
            meshes.append(mesh)
            if len(meshes)==2:
                break
    if not meshes:
        path = package+"/SM_FieldGrassTuft"
        mesh = assets.load_asset(path) if assets.does_asset_exist(path) else None
        if not mesh:
            material = make_material(package,"M_FieldGrassBlade",(),tint=unreal.LinearColor(.115,.185,.048,1))
            rng = random.Random(617)
            verts, uvs, indices = [], [], []
            for blade in range(40):
                angle = rng.uniform(0,math.tau)
                radius = 24*math.sqrt(rng.random())
                x,y = radius*math.cos(angle),radius*math.sin(angle)
                height,width,lean = rng.uniform(17,40),rng.uniform(.55,1.25),rng.uniform(4,17)
                c,s = math.cos(angle),math.sin(angle)
                start = len(verts)
                for offset,side,z in ((0,-width,0),(0,width,0),(lean*.3,-width*.65,height*.62),
                                      (lean*.3,width*.65,height*.62),(lean,0,height)):
                    verts.append(unreal.Vector(x+c*offset-s*side,y+s*offset+c*side,z))
                    uvs.append(unreal.Vector2D(.5+side/(2*width),z/height))
                for a,b,c in ((0,2,1),(1,2,3),(2,4,3)):
                    indices.extend(start+i for i in (a,b,c,c,b,a))
            mesh = unreal.CrossroadsWorldBake.create_road_mesh(path,verts,uvs,indices,material)
            if not mesh or not assets.save_loaded_asset(mesh):
                raise RuntimeError("Could not create field grass tuft")
        meshes.append(mesh)
    path = package+"/GT_CrossroadsGrass"
    grass = assets.load_asset(path) if assets.does_asset_exist(path) else None
    if not grass:
        grass = unreal.AssetToolsHelpers.get_asset_tools().create_asset("GT_CrossroadsGrass",package,unreal.LandscapeGrassType,None)
    if not grass:
        raise RuntimeError("Could not create regional landscape grass type")
    varieties = []
    for mesh in meshes:
        variety = unreal.GrassVariety()
        for key,value in (("grass_mesh",mesh),("grass_density",unreal.PerPlatformFloat(default=180./len(meshes))),
                          ("start_cull_distance",unreal.PerPlatformInt(default=5500)),
                          ("end_cull_distance",unreal.PerPlatformInt(default=8500)),
                          ("random_rotation",True),("align_to_surface",True),("cast_dynamic_shadow",False)):
            variety.set_editor_property(key,value)
        varieties.append(variety)
    grass.set_editor_property("grass_varieties",varieties)
    if not assets.save_loaded_asset(grass):
        raise RuntimeError("Could not save regional landscape grass type")
    unreal.log("Crossroads: landscape grass meshes: "+", ".join(m.get_path_name() for m in meshes))
    return grass
