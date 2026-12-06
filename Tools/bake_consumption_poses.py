"""Offline authoring tool. Bake survivor hand-to-mouth and injector clips into a glTF rig."""
from pathlib import Path
import runpy
import numpy as np
from scipy.spatial.transform import Rotation

tools = Path(__file__).resolve().parent
source = tools.parent / "SourceArt/Crossroads"
glb = runpy.run_path(str(tools / "prepare_sidearm_glb.py"))
read = runpy.run_path(str(tools / "prepare_viewmodel_gear.py"))["read_accessor"]
model, binary = glb["read_glb"](source / "Survivor/SK_Survivor.glb")
from copy import deepcopy
nodes = model["nodes"]
reference_nodes=deepcopy(nodes)
by_name = {n.get("name"): i for i, n in enumerate(nodes)}
parents = {child: i for i, n in enumerate(nodes) for child in n.get("children", [])}
idle = next(a for a in model.pop("animations") if a["name"] == "SurvivorIdle")
for channel in idle["channels"]:
    target = channel["target"]
    path = target["path"]
    accessor = idle["samplers"][channel["sampler"]]["output"]
    nodes[target["node"]][path] = list(read(model, binary, accessor, 4 if path == "rotation" else 3)[0])

def world(i):
    n = nodes[i]
    m = np.eye(4)
    m[:3,:3] = Rotation.from_quat(n.get("rotation", [0,0,0,1])).as_matrix() @ np.diag(n.get("scale", [1,1,1]))
    m[:3,3] = n.get("translation", [0,0,0])
    return world(parents[i]) @ m if i in parents else m

def accessor(rows, kind):
    values = np.array(rows, dtype="<f4")
    binary.extend(bytes(-len(binary) % 4))
    offset = len(binary)
    binary.extend(values.tobytes())
    views = model["bufferViews"]
    views.append(dict(buffer=0, byteOffset=offset, byteLength=values.nbytes))
    acc = model["accessors"]
    acc.append(dict(bufferView=len(views)-1, componentType=5126, count=len(values), type=kind,
                    min=values.min(axis=0).tolist(), max=values.max(axis=0).tolist()))
    return len(acc)-1

def unit(v):
    return v / np.linalg.norm(v)

def turn(bone, child, target):
    mat = world(bone)
    origin = mat[:3,3]
    aim = unit(target-origin)
    current = unit(world(child)[:3,3]-origin)
    axis = np.cross(current, aim)
    angle = np.arctan2(np.linalg.norm(axis), np.dot(current, aim))
    delta = Rotation.from_rotvec(unit(axis)*angle) if np.linalg.norm(axis)>1e-7 else Rotation.identity()
    parent = Rotation.from_matrix(world(parents[bone])[:3,:3])
    nodes[bone]["rotation"] = (parent.inv()*delta*parent*Rotation.from_quat(nodes[bone]["rotation"])).as_quat().tolist()

arm, elbow, wrist = [by_name[n] for n in ("RightArm","RightForeArm","RightHand")]
shoulder = world(arm)[:3,3]
rest_hand = world(wrist)[:3,3]
rest_elbow = world(elbow)[:3,3]
upper, lower = np.linalg.norm(rest_elbow-shoulder), np.linalg.norm(rest_hand-rest_elbow)
rest = {i:list(nodes[i]["rotation"]) for i in (arm,elbow)}
model["animations"]=[]
for name, duration, offset in [("Sip",2.4,(0,.035,.07)),("Smoke",3.5,(.024,.025,.08)),
                                ("Swallow",2.,(.018,.035,.045)),("Inject",1.6,(0,0,.035))]:
    target = world(by_name["LeftForeArm" if name=="Inject" else "Head"])[:3,3]+offset
    time = np.linspace(0,duration,41)
    tracks = {arm:[],elbow:[]}
    for phase in time/duration:
        for i,q in rest.items(): nodes[i]["rotation"]=q
        fraction=np.clip(min((phase-.10)/.43,(1-phase)/.26),0,1)
        fraction=fraction*fraction*(3-2*fraction)
        hand=rest_hand+(target-rest_hand)*fraction
        axis=unit(hand-shoulder)
        distance=np.clip(np.linalg.norm(hand-shoulder),abs(upper-lower)+.0001,upper+lower-.0001)
        bend=rest_elbow-shoulder
        side=unit(bend-np.dot(bend,axis)*axis)
        along=(distance**2+upper**2-lower**2)/(2*distance)
        turn(arm,elbow,shoulder+along*axis+side*np.sqrt(max(0,upper**2-along**2)))
        turn(elbow,wrist,shoulder+distance*axis)
        for i,rows in tracks.items():
            q=np.array(nodes[i]["rotation"])
            rows.append(-q if rows and np.dot(rows[-1],q)<0 else q)
    anim=dict(name=name,samplers=[],channels=[])
    clock=accessor(time[:,None],"SCALAR")
    for i,rows in tracks.items():
        nodes[i]["rotation"]=rest[i]
        anim["channels"].append(dict(sampler=len(anim["samplers"]),target=dict(node=i,path="rotation")))
        anim["samplers"].append(dict(input=clock, output=accessor(rows,"VEC4"),interpolation="LINEAR"))
    # Carry the unsupported arm and torso in their relaxed idle pose on the existing survivor skeleton.
    hold_clock=accessor([[0],[duration]],"SCALAR")
    for channel in idle["channels"]:
        target=channel["target"]
        node,path=target["node"],target["path"]
        if node in tracks and path=="rotation": continue
        value=nodes[node][path]
        anim["channels"].append(dict(sampler=len(anim["samplers"]),target=target))
        anim["samplers"].append(dict(input=hold_clock,output=accessor([value,value],"VEC4" if path=="rotation" else "VEC3")))
    model["animations"].append(anim)
model["nodes"]=reference_nodes
glb["write_glb"](source / "Consumables/UseActions.glb", model, binary)
