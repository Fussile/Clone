"""Pose the existing survivor skin in the Makarov idle grip and bind each hand to its field weapon."""
import json
import math
from pathlib import Path
import runpy

TOOLS = Path(__file__).parent


def held_sections(source):
    gear = runpy.run_path(str(TOOLS/"prepare_viewmodel_gear.py"))
    arms = runpy.run_path(str(TOOLS/"player_viewmodel_arms.py"))
    transforms = runpy.run_path(str(TOOLS/"arsenal_world_mesh.py"))
    multiply, matrix = transforms["multiply"], transforms["matrix"]
    doc, data = gear["GLB"]["read_glb"](source/"Arsenal"/"makarov_pm_fps_animations.glb")
    read = lambda index, width: gear["read_accessor"](doc, data, index, width)
    nodes = [n.copy() for n in doc["nodes"]]
    clip = next(a for a in doc["animations"] if "MK_Idle" in a["name"])
    for channel in clip["channels"]:
        target = channel["target"]
        key = target["path"]
        nodes[target["node"]][key] = read(clip["samplers"][channel["sampler"]]["output"],4 if key=="rotation" else 3)[0]
    world = {}
    def visit(i, parent):
        world[i] = multiply(parent,matrix(nodes[i]))
        for child in nodes[i].get("children", ()):
            visit(child,world[i])
    for i in doc["scenes"][0]["nodes"]:
        visit(i,matrix({}))
    skin = doc["skins"][0]
    joints = skin["joints"]
    names = [nodes[i]["name"] for i in joints]
    posed = [multiply(world[i],inv) for i,inv in zip(joints,read(skin["inverseBindMatrices"],16))]
    gun = posed[names.index("Body_015")]
    axes = [gun[i:i+3] for i in (0,4,8)]
    def weapon_frame(vector, is_point):
        v = [v-g if is_point else v for v,g in zip(vector,gun[12:15])]
        return [sum(x*y for x,y in zip(v,a))/sum(x*x for x in a) for a in axes]
    fit = json.loads((source/"PlayerArms"/"fits.json").read_text())["Makarov"]["bones"]
    side_by_joint = {entry[0]:bone.split("_")[2] for bone,entry in fit.items()}
    out = []
    for section, texture, attrs, indices in arms["fitted_sections"](source/"PlayerArms","Makarov"):
        if section=="ViewmodelUpperSleeves": continue
        sides = []
        for i,(ids,weights) in enumerate(zip(attrs["JOINTS_0"],attrs["WEIGHTS_0"])):
            sides.append(side_by_joint[ids[weights.index(max(weights))]])
            for attr in ("POSITION","NORMAL"):
                point = attr=="POSITION"
                v = attrs[attr][i]
                vec = [sum(w*(sum(posed[j][k+4*c]*v[c] for c in range(3)) + (posed[j][12+k] if point else 0))
                           for j,w in zip(ids,weights) if w) for k in range(3)]
                v = weapon_frame(vec,point)
                if not point:
                    length = math.sqrt(sum(x*x for x in v))
                    v = [x/length for x in v]
                attrs[attr][i] = v
        for side in ("L","R"):
            faces = [v for i in range(0,len(indices),3) if sides[indices[i]]==side for v in indices[i:i+3]]
            if not faces: continue
            used = list(dict.fromkeys(faces))
            remap = {v:i for i,v in enumerate(used)}
            out.append((side,section,texture,{k:[attrs[k][i] for i in used] for k in ("POSITION","NORMAL","TEXCOORD_0")},
                        [remap[v] for v in faces]))
    return out


def fitted_grips(name, sections, doc):
    # Palm / fingertip contact centres on the posed source skin, in gun-local metres.
    centers = {}
    for side,section,_,attrs,_ in sections:
        if section=="ViewmodelGloves":
            centers[side] = [sum(v)/len(v) for v in zip(*attrs["POSITION"])]
    skin = doc["skins"][0]
    bones = [doc["nodes"][i]["name"] for i in skin["joints"]]
    for side,section,texture,attrs,indices in sections:
        if name=="Knife" and side=="L": continue
        # The left hand holds the riser while the right follows the nock.
        if name.endswith("Bow"):
            depth = {"WoodenBow":(.112,-.127),"PrimitiveBow":(.087,-.112),"CompoundBow":(.09,-.098)}[name]
            target = (0,0,depth[side=="R"])
            if name=="CompoundBow" and side=="R":
                target=(-.009,0,-.112)
            bone = "FieldRoot" if side=="L" else "StringDraw"
        elif name=="Crossbow":
            target = (0,-.035,.03) if side=="L" else (0,-.065,-.24)
            bone = "FieldRoot"
        else:
            target = (-.09,-.030,.015)
            bone = "Motion_Blade"
        output = {"TEXCOORD_0":attrs["TEXCOORD_0"]}
        for key in ("POSITION","NORMAL"):
            rows = []
            for row in attrs[key]:
                point = key=="POSITION"
                v = [x-y if point else x for x,y in zip(row,centers[side])]
                if name=="Knife":  # Turn the closed grip around the transverse handle.
                    v = [v[1],-v[0],v[2]]
                rows.append([x+t if point else x for x,t in zip(v,target)])
            output[key]=rows
        nocking = side == "R" and "NockHand" in bones
        if nocking:
            bone = "NockHand"
        count=len(output["POSITION"])
        output["JOINTS_0"]=[(bones.index(bone),0,0,0)]*count
        output["WEIGHTS_0"]=[(1,0,0,0)]*count
        if name=="CompoundBow" and side=="R" and not nocking:
            # The long centre string segment interpolates 36% draw weight at the nock.
            output["JOINTS_0"]=[(bones.index("StringDraw"),bones.index("FieldRoot"),0,0)]*count
            output["WEIGHTS_0"]=[(.361,.639,0,0)]*count
        yield section,texture,output,indices
