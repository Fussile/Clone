"""Prepare matching static and animated field weapons from the same rest geometry."""
import copy
import lzma
import math
from pathlib import Path
import runpy
import zipfile

PACKS = {
    "PrimitiveBow": "cool_bow_primitive.glb",
    "WoodenBow": "wooden_bow_free.glb",
    "CompoundBow": "compound-bow.zip",
    "Crossbow": "crossbow_rigged_and_animated.glb",
    "Knife": "knife-animated_fps1.zip",
}


def build_models(name, directory, output, glb):
    output.mkdir(parents=True, exist_ok=True)
    path = output / "Action.glb"
    path.write_bytes(lzma.decompress((directory / (name + ".glb.xz")).read_bytes()))
    model, binary = glb["read_glb"](path)
    def image_data(data, mime, label):
        binary.extend(bytes(-len(binary) % 4))
        index = len(model["bufferViews"])
        model["bufferViews"].append(dict(buffer=0, byteOffset=len(binary), byteLength=len(data)))
        binary.extend(data)
        return dict(bufferView=index, mimeType=mime, name=label)
    pack = directory / PACKS[name]
    if pack.suffix == ".glb":
        donor, pixels = glb["read_glb"](pack)
        material = donor["materials"][0].copy()
        # Source samplers, texture indices and texture coordinates stay intact.
        for key in ("samplers", "textures", "extensionsUsed"):
            if key in donor: model[key] = donor[key]
        model["images"] = []
        for i, image in enumerate(donor["images"]):
            view = donor["bufferViews"][image["bufferView"]]
            start = view.get("byteOffset", 0)
            model["images"].append(image_data(pixels[start:start+view["byteLength"]],image["mimeType"],name+str(i)))
    else:
        base = "textures/knifeColor.png" if name == "Knife" else "textures/blinn1_Base_Color.png"
        with zipfile.ZipFile(pack) as archive:
            model["images"] = [image_data(archive.read(base),"image/png",name+"Color")]
        for suffix in ("Normal", "MetalRough"):
            model["images"].append(image_data((directory / (name+suffix+".jpg")).read_bytes(),"image/jpeg",name+suffix))
        model["textures"] = [{"source":i} for i in range(3)]
        material = {"pbrMetallicRoughness":{"baseColorTexture":{"index":0},"metallicRoughnessTexture":{"index":2}},
                    "normalTexture":{"index":1}}
    for section in model["materials"]:
        section.update(material, name=section["name"], doubleSided=True)
    binary.extend(bytes(-len(binary) % 4))
    glb["write_glb"](path,model,binary)
    world = copy.deepcopy(model)
    world["nodes"] = [{"name":"World","mesh":0}]
    world["scenes"] = [{"nodes":[0]}]
    for key in ("skins","animations"): del world[key]
    for prim in world["meshes"][0]["primitives"]:
        for key in ("JOINTS_0","WEIGHTS_0"): del prim["attributes"][key]
    glb["write_glb"](output / "World.glb",world,binary)


def nock_animation(name, model, data):
    """Give the nocking hand and arrow their own motion independent of the string."""
    access = runpy.run_path(str(Path(__file__).with_name("fit_survivor_gear.py")))
    append, read = access["append"], access["read_rows"]
    skin = model["skins"][0]
    root = skin["skeleton"]
    hand = len(model["nodes"])
    model["nodes"].append(dict(name="NockHand"))
    model["nodes"][root].setdefault("children", []).append(hand)
    joint = len(skin["joints"])
    skin["joints"].append(hand)
    identity = (1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1)
    matrices = read(model,data,skin["inverseBindMatrices"],"16f") + [identity]
    skin["inverseBindMatrices"] = append(model,data,matrices,"16f","MAT4",5126)

    def channel(clip, times, positions):
        clip["channels"].append(dict(sampler=len(clip["samplers"]),target=dict(node=hand,path="translation")))
        clip["samplers"].append(dict(input=append(model,data,[(t,) for t in times],"f","SCALAR",5126),
                                     output=append(model,data,positions,"3f","VEC3",5126)))
        clock = model["accessors"][clip["samplers"][-1]["input"]]
        clock.update(min=[min(times)],max=[max(times)])

    normal = model["animations"][0]
    crossbow = name == "Crossbow"
    travel = 0. if crossbow else -.28*(.361 if name=="CompoundBow" else 1.)
    channel(normal, [0.,1.] if not crossbow else [0.,.65], [(0,0,0),(0,0,travel)])
    retry = dict(name="MissNock",channels=[],samplers=[])
    # Hand approaches laterally, catches the edge, backs off, and seats the nock.
    channel(retry,[0.,.13,.23,.32,.42,.53],
            [(0,0,0),(.055,-.025,-.04),(.034,.006,-.012),(.062,.012,-.036),(.013,.003,-.005),(0,0,0)])
    model["animations"].append(retry)
    if not crossbow:
        # A light shaft, point and two vane planes, in the same glTF metre frame as the grip.
        x,z = {"PrimitiveBow":(0,-.112),"WoodenBow":(0,-.127),"CompoundBow":(-.009,-.112)}[name]
        vertices,indices = [],[]
        for depth,radius in ((0.,.003),(.60,.003),(.60,.009),(.64,.0002)):
            for i in range(6):
                a = math.tau*i/6
                vertices.append((x+radius*math.cos(a),radius*math.sin(a),z+depth))
        for ring in range(3):
            for i in range(6):
                a,b=6*ring+i,6*ring+(i+1)%6
                indices.extend((a,b,b+6,a,b+6,a+6))
        for i in range(3):
            a=math.tau*i/3
            start=len(vertices)
            vertices.extend([(x,0,z+.018),(x+.014*math.cos(a),.014*math.sin(a),z+.032),(x,0,z+.093)])
            indices.extend((start,start+1,start+2))
        count=len(vertices)
        attrs=dict(POSITION=append(model,data,vertices,"3f","VEC3",5126),
                   JOINTS_0=append(model,data,[(joint,0,0,0)]*count,"4H","VEC4",5123),
                   WEIGHTS_0=append(model,data,[(1,0,0,0)]*count,"4f","VEC4",5126))
        mat=len(model["materials"])
        model["materials"].append(dict(name="NockedArrow",doubleSided=True,
            pbrMetallicRoughness=dict(baseColorFactor=[.30,.17,.075,1.],metallicFactor=0.,roughnessFactor=.8)))
        model["meshes"][0]["primitives"].append(dict(material=mat,attributes=attrs,
            indices=append(model,data,[(i,) for i in indices],"H","SCALAR",5123)))


def prepare(tools, source, art, import_asset):
    import unreal
    glb = runpy.run_path(str(tools/"prepare_sidearm_glb.py"))
    import_rig = runpy.run_path(str(tools/"prepare_arsenal.py"))["import_rig"]
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    directory = source/"Archery"
    helpers=runpy.run_path(str(tools/"field_hands.py"))
    append=runpy.run_path(str(tools/"player_viewmodel_arms.py"))["append_sections"]
    sections=None
    for name in PACKS:
        archery = name != "Knife"
        dest = f"{art}/Arsenal/{name}/" + ("NockHands" if archery else "FieldHands")
        rig = unreal.load_asset(dest+"/Rig0") if assets.does_asset_exist(dest+"/Rig0") else None
        world = unreal.load_asset(dest+"/World") if assets.does_asset_exist(dest+"/World") else None
        if not (rig and world and assets.does_asset_exist(dest+"/Presentation0") and (not archery or assets.does_asset_exist(dest+"/NockFumble"))):
            output = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()))/"FieldWeapons"/name
            build_models(name,directory,output,glb)
            world = import_asset(output/"World.glb",dest,unreal.StaticMesh)
            if sections is None:
                sections=helpers["held_sections"](source)
            path=output/"Action.glb"
            model,data=glb["read_glb"](path)
            if archery:
                nock_animation(name,model,data)
            append(model,data,model["meshes"][0],helpers["fitted_grips"](name,sections,model),name)
            data.extend(bytes(-len(data)%4))
            glb["write_glb"](path,model,data)
            import_rig(path,dest,{"Idle":"Action","NockFumble":"MissNock"} if archery else {})
            rig = unreal.load_asset(dest+"/Rig0")
        if assets.get_metadata_tag(world,"FieldMounts") != "1":
            if not unreal.CrossroadsWorldBake.prepare_field_mounts(world,rig):
                raise RuntimeError(f"Missing rest landmarks for {name}")
            assets.set_metadata_tag(world,"FieldMounts","1")
            if not assets.save_loaded_asset(world) or not assets.save_loaded_asset(rig):
                raise RuntimeError(f"Could not save {name} landmarks")
