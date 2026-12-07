"""Fit the survivor hand skin on Python357 to the service weapons' grip positions."""
import json
import lzma
from pathlib import Path
import tempfile

import numpy as np
from scipy.spatial.transform import Rotation
from bake_service_firearms import rows, read_glb
from fit_service_viewmodels import fit


def landmarks(name, folder):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "Rig.glb"
        path.write_bytes(lzma.decompress((folder/(name+".xz")).read_bytes()))
        model, data = read_glb(path)
    if name != "Python357":
        fit(name, model, data)
    names = [model["nodes"][i]["name"] for i in model["skins"][0]["joints"]]
    sums=np.zeros((len(names),3)); totals=np.zeros(len(names))
    for p in model["meshes"][0]["primitives"]:
        if not model["materials"][p["material"]]["name"].startswith("Viewmodel"):
            continue
        a=p["attributes"];v=rows(model,data,a["POSITION"])
        for j,w in zip(rows(model,data,a["JOINTS_0"]).T,rows(model,data,a["WEIGHTS_0"]).T):
            np.add.at(sums,j,v*w[:,None]);np.add.at(totals,j,w)
    return names, sums / np.maximum(totals[:,None], 1.e-9)


def joints(names, model, side):
    if model=="DesertEagle":
        keys=[f"DEF-upper_arm.{side}_",f"DEF-forearm.{side}_",f"DEF-hand.{side}_"]
        keys += [f"DEF-{digit}.{i:02}.{side}_" for digit in ("thumb","f_index","f_middle","f_ring","f_pinky") for i in (1,2,3)]
    else:
        keys=[f"upperarm_L.{side}_",f"twist_arm_2_L.{side}_",f"hand_L.{side}_"]
        for digit in ("thumb","index","middle","ring","pink"):
            order=("","002","001") if digit=="thumb" else ("001","002","003") if digit=="ring" else ("003","002","001")
            keys += [digit+"_L"+("."+suffix if suffix else "")+"."+side+"_" for suffix in order]
    return [next(i for i,n in enumerate(names) if n.startswith(k)) for k in keys]


def bake(folder):
    _, source=landmarks("Python357",folder)
    output={}
    for model in ("DesertEagle","PumpShotgun"):
        names, target=landmarks(model,folder)
        fits=[]
        for hand,side in enumerate(("L","R")):
            ids=joints(names,model,side)
            p=source[hand*18:hand*18+18]
            if model=="DesertEagle" or side=="R":
                # Seat the Python firing index on the Eagle trigger and remove
                # the cant of the Python donor. Preserve the two-hand grip.
                f=np.array([.965,-.2546,-.0622]);f/=np.linalg.norm(f)
                z=np.cross(f,[.27143,.96229,-.01795]);z/=np.linalg.norm(z)
                rot=np.stack([f,np.cross(z,f),z])
                trigger=np.array([.104,-.043,.001])
                if model=="PumpShotgun":
                    rot=Rotation.from_euler("z",-32,degrees=True).as_matrix()@rot
                    trigger=np.array([.369,-.048,.002])
                positions=(p-source[26])@rot.T + trigger
                positions[0,0]-=.15
            else:
                # Keep the pump's palm roll and finger curl. Its donor's
                # oversized gloves hung below both contact surfaces.
                q=target[ids]
                rot,_=Rotation.align_vectors(q[3:]-q[2],p[3:]-p[2])
                rot=rot.as_matrix()
                positions=q.copy()
                positions[2:]=q[2]+(q[2:]-q[2])*.76
                positions[2:]+=[.0,.065,0.]
                positions[0,0]-=.12
                positions[1,1]+=.024
            for idx,src,dst in zip(ids,p,positions):
                # The firing hand stays on the pistol receiver during recoil
                # and reload. The support arm retains the fitted reload tracks.
                dest=names.index("Weapon_0726") if model=="DesertEagle" and side=="R" else idx
                affine=np.column_stack((rot,dst-rot@src))
                fits.append([dest,affine.round(7).tolist()])
        output[model]=fits
    (folder/"HandFits.json").write_text(json.dumps(output,separators=(",",":"))+"\n")


if __name__=="__main__":
    bake(Path(__file__).resolve().parents[1]/"SourceArt/Crossroads/ServiceFirearms")
