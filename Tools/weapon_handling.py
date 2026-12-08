"""Bake handling variants beside the original clips, on their original skeletons."""
import math
from pathlib import Path
import shutil

import unreal

# Loading-hand roots, loose parts and contact phase for each prepared viewmodel.
# Some service rigs flatten every finger into a sibling. Select that side explicitly.
PROFILES = {
    "Sidearm": ("OpticArms","SK_SidearmViewmodel",24,.67,("Hand_L_016","Pmag_061")),
    "Sniper": ("FittedArms","SK_SniperViewmodel",118,.68,("L_wrist_03","Sniper_mag")),
    "Makarov": ("OpticArms","Rig0",16,.70,("Hand_L_021","Mag_019")),
    "Python357": ("SurvivorGrip","Rig0",30,None,()),
    "ScrapRifle": ("CombinedArms","Rig0",100,.69,("Hand_L_015","Mag_060")),
    "AK12": ("SightActions","Rig0",95,1.46/1.83,("R0_n11","R0_n77","R0_n78")),
    "HK416": ("SightActions","Rig0",83,.70,("R0_n33","R43_n64")),
    "MP7": ("SightActions","Rig0",41,1.46/1.83,("R0_n35","R0_n36","R0_n183")),
    "Scorpion": ("SightActions","Rig0",61,1.46/1.83,("R0_n698","R0_n699","R0_n1081","R0_n1082")),
    "DesertEagle": ("SurvivorGrip","Rig0",27,.70,("Magazine_0732","Mag_Bullet_0712")),
    "PumpShotgun": ("SurvivorGrip","Rig0",102,1.30/2.1083,("Shell_062",)),
}


def prepare_trim(assets):
    # Cosmetic geometry in Unreal mesh space. Raised edges catch light even at
    # inventory-preview scale and the open sling has a readable side silhouette.
    steel = unreal.load_asset("/Game/Art/Crossroads/Building/M_DefenseSteel")
    for name in ("MagazineExtension","MagazineTab","GripBinding","BarrelCollar","SlingLoop","BoltKnob"):
        path = f"/Game/Art/Crossroads/Arsenal/{name}/{name}"
        if assets.does_asset_exist(path):
            continue
        if name == "SlingLoop":
            rings = [[(math.cos(t)*11, y, math.sin(t)*2.8-1.8) for t in [i*math.tau/32 for i in range(32)]]
                     for y in (-.46,.46)]
        elif name == "BarrelCollar":
            rings = [[(x,r*math.cos(i*math.tau/16),r*math.sin(i*math.tau/16)) for i in range(16)]
                     for x,r in [(-4.5,1.55),(-4.1,2.),(-3.6,2.),(-3.4,1.7),(3.4,1.7),(3.6,2.),(4.1,2.),(4.5,1.55)]]
        else:
            profiles = {"MagazineExtension": [(-5,.84),(-4.7,1.),(-4.2,1.),(-4.,.88),(3.9,.85),(4.,.73)],
                        "MagazineTab": [(-1.8,.66),(-1.4,1.),(-.9,1.),(1.5,.8)],
                        "GripBinding": [(i*.36-3.6,1. if i%2 else .91) for i in range(21)],
                        "BoltKnob": [(-2,.4),(-1,.92),(0,1.),(1,.92),(2,.4)]}
            rings = [[(r*2.25*math.cos(i*math.tau/8)+(.11*z if name=="MagazineExtension" else 0.),
                       r*1.45*math.sin(i*math.tau/8),z) for i in range(8)] for z,r in profiles[name]]
        count = len(rings[0])
        vertices = [unreal.Vector(*v) for ring in rings for v in ring]
        uv = [unreal.Vector2D(i/count,j/(len(rings)-1)) for j in range(len(rings)) for i in range(count)]
        indices = []
        for j in range(len(rings)-1):
            for i in range(count):
                a,b=j*count+i,j*count+(i+1)%count
                indices.extend((a,b+count,b,a,a+count,b+count))
        if name=="SlingLoop":
            # Four sides of a ribbon, including its inner edge.
            for v in list(vertices):
                vertices.append(unreal.Vector(.90*v.x,v.y,.72*(v.z+1.8)-1.8))
            uv.extend(list(uv))
            start=2*count
            indices.extend(v+start for v in list(reversed(indices)))
            for j in range(2):
                for i in range(count):
                    a,b = j*count+i,j*count+(i+1)%count
                    cap=[a,b,b+start,a,b+start,a+start]
                    indices.extend(cap if j==0 else reversed(cap))
        else:
            for i in range(1,count-1):
                last=(len(rings)-1)*count
                indices.extend((0,i,i+1,last,last+i+1,last+i))
        mesh = unreal.CrossroadsWorldBake.create_road_mesh(path,vertices,uv,indices,steel)
        if not mesh or not assets.save_loaded_asset(mesh):
            raise RuntimeError(f"Could not create cosmetic {name}")


def prepare_palms():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    wrists = {
        "Sidearm":("Hand_L_016","Hand_R_038"), "Sniper":("L_wrist_03","R_wrist_027"),
        "Makarov":("Hand_L_021","Hand_R_042"), "ScrapRifle":("Hand_L_015","Hand_R_037"),
        "AK12":("R0_n12","R0_n35"), "HK416":("R0_n34","R0_n17"),
        "MP7":("R0_n36","R0_n82"), "Scorpion":("R0_n699","R0_n873"),
        "Python357":("R0_n11","R0_n35"), "DesertEagle":("DEF-hand.L_0458","Weapon_0726"),
        "PumpShotgun":("hand_L.L_010","hand_L.R_035"),
        "PrimitiveBow":("FieldRoot","NockHand"),"WoodenBow":("FieldRoot","NockHand"),
        "CompoundBow":("FieldRoot","NockHand"),"Crossbow":("FieldRoot","NockHand"),
        "Knife":(None,"Motion_Blade")}
    project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    for model, pair in wrists.items():
        folder, rig_name = PROFILES[model][:2] if model in PROFILES else ("FieldHands" if model=="Knife" else "NockHands","Rig0")
        relative = f"Art/Crossroads/Arsenal/{model}/{folder}/{rig_name}"
        rig = assets.load_asset("/Game/"+relative)
        if assets.get_metadata_tag(rig,"PalmMarkers") == "2":
            continue
        source = project/"Content"/(relative+".uasset")
        backup = project/"Saved/CrossroadsReview/BeforePalmMarkers"/(relative+".uasset")
        if source.exists() and not backup.exists():
            backup.parent.mkdir(parents=True,exist_ok=True)
            shutil.copy2(source,backup)
        component=unreal.SkeletalMeshComponent()
        component.set_skeletal_mesh_asset(rig)
        names = {str(component.get_bone_name(i)).replace(".","_"):component.get_bone_name(i) for i in range(component.get_num_bones())}
        for side,joint in zip(("Left","Right"),pair):
            if joint and not unreal.CrossroadsWorldBake.bake_palm_marker(rig,names[joint.replace(".","_")],"GripPalm"+side):
                raise RuntimeError(f"Missing {side} palm geometry on {model}")
        assets.set_metadata_tag(rig,"PalmMarkers","2")
        if not assets.save_loaded_asset(rig):
            raise RuntimeError(f"Could not save the palm sockets on {model}")


def prepare():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    prepare_trim(assets)
    for model,(folder,rig_name,length,fraction,roots) in PROFILES.items():
        path = f"/Game/Art/Crossroads/Arsenal/{model}/{folder}/"
        rig = assets.load_asset(path+rig_name)
        if not rig:
            raise RuntimeError(f"Missing equipped rig {path}{rig_name}")
        component = unreal.SkeletalMeshComponent()
        component.set_skeletal_mesh_asset(rig)
        bones = [str(component.get_bone_name(i)) for i in range(component.get_num_bones())]
        moving = list(roots)
        if model in ("PumpShotgun","DesertEagle"):
            moving.extend(n for n in bones if (".L" in n or "_L_" in n) and
                          not any(k in n.lower() for k in ("shoulder","upper","breast",".r","_r_")))
        if model == "Python357":
            moving.extend(n for n in bones if n.startswith("R0_n") and 10 <= int(n[4:]) <= 31)
        missing = set(moving)-set(bones)
        if missing:
            raise RuntimeError(f"{model} missing handling bones {sorted(missing)}")
        clips = {"Sidearm":["ViewmodelReload","ViewmodelReloadEmpty"],"Sniper":["SniperReload"],
                 "Python357":["Reload",*(f"Insert{i}" for i in range(1,6))]}.get(model,["Reload"])
        for name in clips:
            target = path+name+"Fumble"
            variant = assets.load_asset(target) if assets.does_asset_exist(target) else None
            if variant and assets.get_metadata_tag(variant,"HandlingPose") == "2":
                continue
            normal = assets.load_asset(path+name)
            if not normal:
                raise RuntimeError(f"Missing handling clip {path}{name}")
            variant = variant or assets.duplicate_loaded_asset(normal,target)
            contact = fraction or 1.66/normal.get_play_length()
            if not unreal.CrossroadsWorldBake.bake_handling_miss(rig,normal,variant,moving,contact,length):
                raise RuntimeError(f"Could not animate {target}")
            assets.set_metadata_tag(variant,"HandlingPose","2")
            if not assets.save_loaded_asset(variant,only_if_is_dirty=False):
                raise RuntimeError(f"Could not save {target}")
