"""Use locally installed Fab packages without baking their vendor assets into the repository."""
import hashlib
import math
import random
import re

import unreal

FOREST = "/Game/Fab/Megascans/Surfaces/Forest_Floor_wgyhdgy"
SPRUCE = "/Game/PN_interactiveSpruceForest"
FOLIAGE = "/Game/PN_FoliageCollection"
PACK_FOLDERS = (SPRUCE[6:],FOLIAGE[6:],"KiteDemo","BlackAlder","MSPresets","STF",FOREST.removeprefix("/Game/"))


def biome_input_revision(project):
    digest = hashlib.sha256()
    for name in ("fab_biomes.py", "regional_water.py", "river_surface.py", "regional_relief.py", "faction_sites.py", "meadow_turf.py", "waterfall_art.py", "watershed.py", "place_biomes.py"):
        digest.update((project/"Tools"/name).read_bytes())
    digest.update((project/"Source/SurvivalWorldEditor/Private/CrossroadsWaterBake.cpp").read_bytes())
    for name in ("Source/SurvivalWorldEditor/Private/CrossroadsReliefBake.cpp", "Tools/biome_layout.py"):
        digest.update((project/name).read_bytes())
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


def plant_banks(batches, meshes, lakes, rivers, height, clear, cover, variants):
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
        _,urban=cover.weights(x,y,z)
        if not water_z-.1 <= z <= water_z+9 or urban>.65:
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


def plant_meshes(records, folder, include, exclude, min_height, max_height, max_width, limit):
    """Keep intact plants and inspect mesh bounds in cm. Ignore words in the pack root."""
    candidates = []
    for asset in records:
        path = str(asset.package_name)[len(folder):].lower()
        if re.search(r"birch|betula|billboard|impost[eo]r|proxy|_lod[0-9_]|mannequin|/demo/|/overview/",path):
            continue
        if not re.search(include,path) or re.search(exclude,path):
            continue
        # Reject obvious size mismatches without loading the mesh or waiting for its build.
        size = unreal.AssetRegistryHelpers.get_tag_value(asset,"ApproxSize") or ""
        dimensions = re.fullmatch(r"(\d+)\s*[xX]\s*(\d+)\s*[xX]\s*(\d+)",size.strip())
        if dimensions:
            x,y,z = map(int,dimensions.groups())
            if min(x,y,z)>0 and (z < min_height-1 or z > max_height+1 or max(x,y) > max_width+1):
                continue
        candidates.append(asset)
    # Sampling across the sorted catalogue avoids taking only numbered copies of the first species.
    stride = max(1,len(candidates)//limit)
    result = []
    for offset in range(stride):
        for asset in candidates[offset::stride]:
            if folder == SPRUCE:
                unreal.log(f"Crossroads: loading woodland candidate {asset.package_name}.")
            mesh = asset.get_asset()
            if mesh is None:
                continue
            box = mesh.get_bounding_box()
            height = box.max.z-box.min.z
            width = max(box.max.x-box.min.x,box.max.y-box.min.y)
            if min_height <= height <= max_height and 0 < width <= max_width:
                result.append(mesh)
                if len(result)==limit:
                    return result
    return result


def forest_meshes(meshes, alder_variants):
    spruce = catalog(SPRUCE,"StaticMesh")
    parts = r"stump|trunk|branch|twig|log[_/0-9]|fallen|dead|cone|rock|cliff|grass|fern|needle"
    trees = r"spruce|picea|conifer|pine|fir(?:[_/0-9]|$)|tree|/meshes/(?:small|full|big|medium|large)/"
    unreal.log(f"Crossroads: selecting woodland trees from {SPRUCE}.")
    parts += r"|snow|frost|winter"
    canopy = plant_meshes(spruce,SPRUCE,trees,parts,1150,4800,2800,4)
    young = plant_meshes(spruce,SPRUCE,trees,parts,55,599,900,2)
    # Use the mature, broadest alders in the overstory as well as along the rivers.
    def spread(mesh):
        box=mesh.get_bounding_box()
        return math.sqrt((box.max.x-box.min.x)*(box.max.y-box.min.y))/100
    broadleaf = sorted((mesh for mesh,h in alder_variants if h>=10),key=spread,reverse=True)[:2]
    if not (canopy or broadleaf):
        canopy = plant_meshes(spruce,SPRUCE,trees,parts,650,1150,1800,2)
    heights = {}
    def register(prefix, variants):
        keys = []
        for i,mesh in enumerate(variants):
            key = f"{prefix}{i}"
            meshes[key] = mesh
            box = mesh.get_bounding_box()
            heights[key] = (box.max.z-box.min.z)/100
            keys.append(key)
        if keys:
            unreal.log(f"Crossroads: {prefix} meshes: "+", ".join(meshes[k].get_path_name() for k in keys))
        return keys
    interior = register("Spruce",canopy)
    reserve = register("WoodlandAlder",broadleaf)
    saplings = register("YoungSpruce",young) or ["FirSapling"]
    if not (interior or reserve):
        # Use an existing evergreen with a harvestable trunk on machines without the optional packs.
        meshes["RegionalFirCanopy"] = meshes["FirSapling"]
        heights["RegionalFirCanopy"] = 15.
        reserve = ["RegionalFirCanopy"]
    if not interior:
        unreal.log_warning(f"Crossroads: no mature spruce found under {SPRUCE}; using available woodland trees.")
    mature = interior + reserve
    # Shorter mature variants form the transition into open ground.
    margins = sorted(mature,key=heights.get)[:2]
    diameters = {n:spread(meshes[n]) for n in mature}
    if "RegionalFirCanopy" in diameters:
        box = meshes["RegionalFirCanopy"].get_bounding_box()
        diameters["RegionalFirCanopy"] *= 1500/max(1,box.max.z-box.min.z)
    return mature, margins, saplings, heights, diameters


def grass_types(package, make_material):
    """Build separate mesh palettes for the three near-field ground-cover habitats."""
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    records = catalog(FOLIAGE,"StaticMesh")
    flowers = r"flower|daisy|daisies|poppy|poppies|clover|buttercup|chamomile|cornflower|lupin"
    ground = r"ground.?foliage|ground.?plant|/plants?/|understory|nettle|fern|plantain|burdock|bracken|hosta"
    grass_names = r"grass|tuft|fescue|turf|meadow.?patch|lawn"
    exclude = flowers+r"|tree|reed|cattail|fern|understory|nettle|dry.?stalk"
    # Prefer low grass clumps. A pack's /Plants folder also contains turf and must
    # not exclude all of its grass from consideration.
    meshes = plant_meshes(records,FOLIAGE,grass_names,exclude,4,80,900,4)
    if not meshes:
        meshes = plant_meshes(records,FOLIAGE,grass_names+"|sedge",exclude,4,150,900,4)
    ground_meshes = plant_meshes(records,FOLIAGE,ground,flowers+"|grass|sedge|tuft",8,180,450,3)
    flower_meshes = plant_meshes(records,FOLIAGE,flowers,r"tree|stump",4,200,650,3)
    if not meshes:
        meshes = plant_meshes(catalog("/Game/STF","StaticMesh"),"/Game/STF",r"grass|tuft",
                              r"ground_tile|terrain|tree|flower|rock|bush",5,160,500,2)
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
    result = {}
    for pin,name,plants,density,start,end in (
            ("FieldGrass","GT_CrossroadsGrass",meshes,180,5500,8500),
            ("GroundFoliage","GT_CrossroadsGroundFoliage",ground_meshes,18,4500,7200),
            ("MeadowFlowers","GT_CrossroadsMeadowFlowers",flower_meshes,12,4200,7000)):
        if not plants:
            unreal.log_warning(f"Crossroads: no {pin} mesh matched in {FOLIAGE}")
            continue
        path = package+"/"+name
        grass = assets.load_asset(path) if assets.does_asset_exist(path) else None
        if not grass:
            grass = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name,package,unreal.LandscapeGrassType,None)
        if not grass:
            raise RuntimeError("Could not create "+path)
        varieties = []
        for mesh in plants:
            variety = unreal.GrassVariety()
            for key,value in (("grass_mesh",mesh),("grass_density",unreal.PerPlatformFloat(default=density/len(plants))),
                              ("start_cull_distance",unreal.PerPlatformInt(default=start)),
                              ("end_cull_distance",unreal.PerPlatformInt(default=end)),
                              ("random_rotation",True),("align_to_surface",True),("cast_dynamic_shadow",False)):
                variety.set_editor_property(key,value)
            varieties.append(variety)
        grass.set_editor_property("grass_varieties",varieties)
        if not assets.save_loaded_asset(grass):
            raise RuntimeError("Could not save "+path)
        unreal.log(f"Crossroads: {pin} meshes: "+", ".join(m.get_path_name() for m in plants))
        result[pin]=grass
    return result
