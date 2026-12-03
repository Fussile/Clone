"""Authoring tool: retarget donor skins and sample the original takes into a single FPS rig.

Requires NumPy, SciPy and Pillow. The editor uses the checked-in bakes.
Use the Python357 rig exported by unpack_firearm.unpack with the existing revolver
takes and Weapons/357_python_revolver_riggedgame_ready.glb as its surface.
For DesertEagle, pass Weapon Anims/desert_eagle__first_person_animations.glb,
a mesh-only glTF export of the FBX inside Weapons/desert-eagle.zip as --surface,
and that ZIP as --archive. PumpShotgun only needs Weapons/animated_shotgun.glb.
All outputs are LZMA-compressed, self-contained glTF binaries.
"""
import argparse
import copy
import io
import lzma
from pathlib import Path
import zipfile

import numpy as np
from PIL import Image
from scipy.spatial.transform import Rotation

from prepare_sidearm_glb import read_glb, write_glb

TYPES = {5121:"u1",5123:"<u2",5125:"<u4",5126:"<f4"}
WIDTH = {"SCALAR":1,"VEC2":2,"VEC3":3,"VEC4":4,"MAT4":16}


def rows(doc, buf, index):
    a = doc["accessors"][index]
    v = doc["bufferViews"][a["bufferView"]]
    dtype = np.dtype(TYPES[a["componentType"]])
    width = WIDTH[a["type"]]
    return np.ndarray((a["count"],width),dtype,buf,v.get("byteOffset",0)+a.get("byteOffset",0),
                      (v.get("byteStride",width*dtype.itemsize),dtype.itemsize)).copy()


def unit(v):
    return v / np.maximum(np.linalg.norm(v,axis=-1,keepdims=True),1e-12)


def pose(doc, buf, clip, times, required):
    tracks = {}
    for ch in clip["channels"]:
        node, path = ch["target"]["node"],ch["target"]["path"]
        if node not in required: continue
        sm = clip["samplers"][ch["sampler"]]
        ts = rows(doc,buf,sm["input"]).ravel()
        vals = rows(doc,buf,sm["output"]).astype(float)
        if path == "rotation":
            flips = np.where((vals[:-1]*vals[1:]).sum(axis=1)<0,-1,1)
            vals[1:] *= flips.cumprod()[:,None]
        tracks[node,path] = np.stack([np.interp(times,ts,v) for v in vals.T],axis=1)
    parents = {c:i for i,n in enumerate(doc["nodes"]) for c in n.get("children",[])}
    result = {}
    def walk(i):
        if i in result: return result[i]
        n = doc["nodes"][i]
        def get(key, default):
            return tracks.get((i,key),np.broadcast_to(n.get(key,default),(len(times),len(default))))
        mat = np.tile(np.eye(4),(len(times),1,1))
        if "matrix" in n:
            mat[:] = np.array(n["matrix"]).reshape(4,4).T
        else:
            mat[:,:3,:3] = Rotation.from_quat(get("rotation",[0,0,0,1]).copy()).as_matrix()*get("scale",[1,1,1])[:,None,:]
            mat[:,:3,3] = get("translation",[0,0,0])
        result[i] = walk(parents[i])@mat if i in parents else mat
        return result[i]
    for i in required: walk(i)
    return result


class Output:
    def __init__(self):
        self.doc = dict(asset={"version":"2.0"},scene=0,scenes=[{"nodes":[0,1]}],
                        buffers=[{}],bufferViews=[],accessors=[],images=[],textures=[],materials=[],
                        skins=[],animations=[],meshes=[{"name":"Held","primitives":[]}],
                        nodes=[{"name":"Rig","children":[]},{"name":"Held","mesh":0,"skin":0}])
        self.buf = bytearray()
        self.images = {}
        self.materials = {}

    def view(self, data):
        self.buf.extend(bytes(-len(self.buf)%4))
        views=self.doc["bufferViews"]
        views.append(dict(buffer=0,byteOffset=len(self.buf),byteLength=len(data)))
        self.buf.extend(data)
        return len(views)-1

    def attr(self, data, kind, component=5126):
        a=np.asarray(data,dtype=TYPES[component]).reshape(-1,WIDTH[kind])
        record=dict(bufferView=self.view(a.tobytes()),count=len(a),type=kind,componentType=component)
        if kind in ("VEC3","SCALAR"):
            record.update(min=a.min(axis=0).tolist(),max=a.max(axis=0).tolist())
        self.doc["accessors"].append(record)
        return len(self.doc["accessors"])-1

    def material(self, doc, buf, original, label):
        key=id(doc),original,label
        if key in self.materials: return self.materials[key]
        mat=copy.deepcopy(doc["materials"][original])
        mat["name"]=label
        mat.pop("extensions",None)
        for container in (mat,mat.get("pbrMetallicRoughness",{})):
            for k,info in container.items():
                if not k.endswith("Texture"): continue
                src=doc["textures"][info["index"]]["source"]
                ik=id(doc),src
                if ik not in self.images:
                    view=doc["bufferViews"][doc["images"][src]["bufferView"]]
                    raw=buf[view.get("byteOffset",0):][:view["byteLength"]]
                    im=Image.open(io.BytesIO(raw)).convert("RGB")
                    im.thumbnail((2048,2048),Image.Resampling.LANCZOS)
                    encoded=io.BytesIO()
                    im.save(encoded,"JPEG",quality=91,subsampling=0)
                    image=len(self.doc["images"])
                    self.doc["images"].append(dict(bufferView=self.view(encoded.getvalue()),mimeType="image/jpeg",name=f"Surface{image}"))
                    self.images[ik]=len(self.doc["textures"])
                    self.doc["textures"].append(dict(source=image))
                info["index"]=self.images[ik]
        self.materials[key]=len(self.doc["materials"])
        self.doc["materials"].append(mat)
        return self.materials[key]


def eagle_material(doc,buf,archive):
    doc.update(materials=[dict(pbrMetallicRoughness={"baseColorTexture":{"index":0},"metallicRoughnessTexture":{"index":2}},
                               normalTexture={"index":1},occlusionTexture={"index":3})],textures=[],images=[])
    with zipfile.ZipFile(archive) as z:
        for code in ("C","N","MR","AO"):
            if code=="MR":
                rough,metal=[Image.open(io.BytesIO(z.read(f"textures/DesertEagle_{v}.png"))).convert("L") for v in ("R","M")]
                dst=io.BytesIO()
                Image.merge("RGB",(Image.new("L",rough.size,255),rough,metal.resize(rough.size))).save(dst,"PNG")
                data=dst.getvalue()
            else: data=z.read(f"textures/DesertEagle_{code}.png")
            doc["bufferViews"].append(dict(buffer=0,byteOffset=len(buf),byteLength=len(data)))
            buf.extend(data)
            doc["textures"].append(dict(source=len(doc["images"])))
            doc["images"].append(dict(bufferView=len(doc["bufferViews"])-1,mimeType="image/png"))


def bake(name, rig, surface, archive, output):
    doc,buf=read_glb(rig)
    out=Output()
    joints=doc["skins"][0]["joints"]
    names=[doc["nodes"][j]["name"] for j in joints]
    ib=rows(doc,buf,doc["skins"][0]["inverseBindMatrices"]).reshape(-1,4,4).transpose(0,2,1)
    clips={a["name"].split("|")[-1].removeprefix("Game"):a for a in doc["animations"]}
    is_pump=name=="PumpShotgun"
    is_colt=name=="Python357"
    ready=clips["Take"] if is_pump else clips["Idle"]
    duration=lambda c:max(doc["accessors"][s["input"]]["max"][0] for s in c["samplers"])
    receiver=names.index("Base_060" if is_pump else "R48_J0" if is_colt else "Weapon_0726")
    # Surveyed rear, muzzle and top in the donor geometry's bind space.
    if is_pump: rear,front,top=(-242,3080,-958),(-242,3080,3130),(-242,3305,-958)
    elif is_colt: rear,front,top=(-.036,0,0),(.224,0,0),(-.036,.022,0)
    else: rear,front,top=(0,-16200,-3659),(0,-16200,-6379),(0,-16454,-3659)
    length={"PumpShotgun":1.02,"Python357":.30,"DesertEagle":.27}[name]
    required=set(joints)
    parents={c:i for i,n in enumerate(doc["nodes"]) for c in n.get("children",[])}
    for i in joints:
        while i in parents:
            i=parents[i];required.add(i)
    rest=pose(doc,buf,ready,[duration(ready) if is_pump else 0.],required)
    bind=np.array([rest[j][0] for j in joints])@ib
    points=np.array([rear,front,top])@bind[receiver,:3,:3].T+bind[receiver,:3,3]
    f=unit(points[1]-points[0]);side=unit(np.cross(f,points[2]-points[0]))
    frame=np.eye(4);frame[:3,:3]=np.array([f,np.cross(side,f),side])*length/np.linalg.norm(points[1]-points[0])
    frame[:3,3]=-frame[:3,:3]@points[0]
    mats=frame@bind
    used=set()
    def add(source,data,p,positions,normals,ji,w,label,mask=None,replacement=False):
        indices=rows(source,data,p["indices"]).ravel()
        if mask is not None: indices=indices.reshape(-1,3)[mask].ravel()
        if not len(indices):return
        vertices,remap=np.unique(indices,return_inverse=True)
        idx=ji[vertices];weights=w[vertices]; used.update(idx[weights>0].tolist())
        # Replacement vertices already share receiver space. Apply their donor joint
        # deltas during animation, without applying a second bind-pose offset.
        matrix=(np.broadcast_to(mats[receiver], (len(vertices),4,4)) if replacement else
                np.einsum("vs,vsij->vij",weights,mats[idx]))
        pos=np.einsum("vij,vj->vi",matrix[:,:3,:3],positions[vertices])+matrix[:,:3,3]
        normal=unit(np.einsum("vij,vj->vi",np.linalg.pinv(matrix[:,:3,:3]).transpose(0,2,1),normals[vertices]))
        attrs=dict(POSITION=out.attr(pos,"VEC3"),NORMAL=out.attr(normal,"VEC3"),
                   JOINTS_0=out.attr(idx,"VEC4",5123),WEIGHTS_0=out.attr(weights,"VEC4"))
        if "TEXCOORD_0" in p["attributes"]:
            attrs["TEXCOORD_0"]=out.attr(rows(source,data,p["attributes"]["TEXCOORD_0"])[vertices],"VEC2")
        out.doc["meshes"][0]["primitives"].append(dict(attributes=attrs,indices=out.attr(remap,"SCALAR",5125),
            material=out.material(source,data,p.get("material",0),label)))
    for n in doc["nodes"]:
        if "mesh" not in n or "skin" not in n:continue
        mesh=doc["meshes"][n["mesh"]]
        for p in mesh["primitives"]:
            label=doc["materials"][p["material"]]["name"]
            if is_colt and label.startswith("GunPart"):continue
            if name=="DesertEagle" and mesh["name"].startswith("Deagle"):continue
            attrs=p["attributes"];pos=rows(doc,buf,attrs["POSITION"]);norm=rows(doc,buf,attrs["NORMAL"])
            ji=rows(doc,buf,attrs["JOINTS_0"]);w=rows(doc,buf,attrs["WEIGHTS_0"])
            if is_pump and n["mesh"] in (3,4,5):
                faces=rows(doc,buf,p["indices"]).reshape(-1,3); z=pos[faces,2].mean(axis=1)
                roles=np.where(z<100,0,np.where(z>1400,2,1)) if n["mesh"]==4 else np.full(len(z),1 if n["mesh"]==3 else 3)
                if n["mesh"] == 4:
                    roles[(z > 1400) & (pos[faces,1].mean(axis=1) < 3080)] = 3
                section = "LoadingShell" if n["mesh"] == 5 else "Shotgun"
                for role in np.unique(roles):
                    add(doc,buf,p,pos,norm,ji,w,f"GunPart{role}_{section}",roles==role)
            else:
                if 'glove' in label.lower():label="ViewmodelGloves"
                elif 'sleeve' in label.lower() or label=="Cloths":label="ViewmodelSleeves"
                add(doc,buf,p,pos,norm,ji,w,label)
    if surface:
        model,data=read_glb(surface)
        if not is_colt:eagle_material(model,data,archive)
        for n in model["nodes"]:
            if "mesh" not in n or (is_colt and n["mesh"]!=0):continue
            for p in model["meshes"][n["mesh"]]["primitives"]:
                attrs=p["attributes"];v=rows(model,data,attrs["POSITION"]);normal=rows(model,data,attrs["NORMAL"])
                if is_colt:
                    pos=v[:,[2,1,0]]*[1,1,-1]*.279+[.1894,-.068,.0045]
                    norm=normal[:,[2,1,0]]*[1,1,-1]
                    src=[model["nodes"][i]["name"].split("_")[0] for i in model["skins"][0]["joints"]]
                    lookup=np.array([names.index("R48_J"+str({"Cylinder":2,"Extractor":9,"Hammer":11,"Trigger":10}.get(b,0))) for b in src])
                    ji=lookup[rows(model,data,attrs["JOINTS_0"])];w=rows(model,data,attrs["WEIGHTS_0"])
                else:
                    pos=v[:,[0,2,1]]*[1,1,-1]*247+[0,-14890,-5080]
                    norm=normal[:,[0,2,1]]*[1,1,-1]
                    joint={"Magazine_Lowpoly":"Magazine_0732","Barrel_Lowpoly":"Charging_Handle_0727",
                           "Back_Hammer_Lowpoly":"Hammer_0730","DesertEagle44Bullet_Lowpoly":"Mag_Bullet_0712"}.get(n["name"],"Weapon_0726")
                    ji=np.zeros((len(v),4),int);ji[:,0]=names.index(joint)
                    w=np.zeros((len(v),4));w[:,0]=1
                faces=rows(model,data,p["indices"]).reshape(-1,3);centres=pos[faces].mean(axis=1)
                if is_colt:
                    roles=np.where(centres[:,0]>.088,2,np.where(centres[:,1]<-.035,0,np.where(ji[faces[:,0],0]==names.index("R48_J2"),3,1)))
                else:
                    role={"Magazine_Lowpoly":3,"Barrel_Lowpoly":2}.get(n["name"],1)
                    roles=np.where(centres[:,1]>-15500,0,role) if n["name"]=="Gun_Lowpoly" else np.full(len(faces),role)
                for role in np.unique(roles):add(model,data,p,pos,norm,ji,w,f"GunPart{role}_{name}",roles==role,replacement=True)
    used=sorted(used|{receiver})
    mapping=np.zeros(len(joints),int)
    for index,j in enumerate(used):
        mapping[j]=index
        out.doc["nodes"][0]["children"].append(index+2)
        out.doc["nodes"].append(dict(name=names[j]))
    for p in out.doc["meshes"][0]["primitives"]:
        a=p["attributes"];a["JOINTS_0"]=out.attr(mapping[rows(out.doc,out.buf,a["JOINTS_0"])],"VEC4",5123)
    nodes=list(range(2,2+len(used))); inverses=[np.eye(4) for _ in used]
    for key,point in zip(("GunRear","GunFront","GunTop"),points):
        local=frame[:3,:3]@point+frame[:3,3]
        parent=out.doc["nodes"][2+used.index(receiver)]
        parent.setdefault("children",[]).append(len(out.doc["nodes"]))
        nodes.append(len(out.doc["nodes"]));out.doc["nodes"].append(dict(name=key,translation=local.tolist()))
        inverse=np.eye(4);inverse[:3,3]=-local;inverses.append(inverse)
    out.doc["skins"].append(dict(joints=nodes,skeleton=0,inverseBindMatrices=out.attr(np.array(inverses).transpose(0,2,1),"MAT4")))
    for role in ("Idle","Walk","Fire","Reload"):
        seq=([clips["Shoot"]] if role=="Fire" else [clips[k] for k in ("ReloadStart","Reload","ReloadEnd")] if role=="Reload" else [ready]) if is_pump else [clips[role]]
        chunks=[];time=0;timeline=[]
        for clip in seq:
            seconds=duration(clip); t=np.linspace(0,seconds,max(2,round(seconds*30)+1))
            fixed=is_pump and role in ("Idle","Walk")
            sample=np.full_like(t,seconds) if fixed else t
            transforms=pose(doc,buf,clip,sample,required)
            chunks.append(np.stack([frame@transforms[joints[j]]@np.linalg.inv(frame@rest[joints[j]][0]) for j in used],axis=1))
            timeline.extend(t+time);time=timeline[-1]+1./30
        matrices=np.concatenate(chunks)
        if is_pump and role=="Walk":matrices[:,:,1,3]+=.008*np.sin(2*np.pi*np.linspace(0,1,len(matrices)))[:,None]
        anim=dict(name="Game"+role,channels=[],samplers=[]);out.doc["animations"].append(anim)
        ti=out.attr(timeline,"SCALAR")
        for k in range(len(used)):
            m=matrices[:,k];scale=np.linalg.norm(m[:,:3,:3],axis=1)
            rot=Rotation.from_matrix(m[:,:3,:3]/np.maximum(scale[:,None,:],1e-12)).as_quat()
            rot[1:]*=np.where((rot[:-1]*rot[1:]).sum(axis=1)<0,-1,1).cumprod()[:,None]
            for key,values in (("translation",m[:,:3,3]),("rotation",rot),("scale",scale)):
                if np.max(np.abs(values-values[:1]))<1e-5:
                    times=out.attr([timeline[0],timeline[-1]],"SCALAR");values=values[[0,-1]]
                else: times=ti
                anim["channels"].append(dict(sampler=len(anim["samplers"]),target=dict(node=k+2,path=key)))
                anim["samplers"].append(dict(input=times,output=out.attr(values,"VEC4" if key=="rotation" else "VEC3")))
    out.buf.extend(bytes(-len(out.buf)%4))
    tmp=output.with_suffix(".glb");write_glb(tmp,out.doc,out.buf)
    output.write_bytes(lzma.compress(tmp.read_bytes(),preset=6));tmp.unlink()


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("name",choices=("Python357","DesertEagle","PumpShotgun"));p.add_argument("rig",type=Path)
    p.add_argument("output",type=Path);p.add_argument("--surface",type=Path);p.add_argument("--archive",type=Path)
    args=p.parse_args();bake(**vars(args))
