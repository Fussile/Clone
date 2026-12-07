"""Bake the content branch's Animals archives with blender -b -P Tools/bake_wildlife.py -- <zip folder> <output folder>."""
import io
import lzma
from pathlib import Path
import sys
import tempfile
import zipfile

import bpy
import numpy as np
from PIL import Image
from scipy.spatial import cKDTree
from scipy.spatial.transform import Rotation
from mathutils import Matrix

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bake_service_firearms import Output, rows
from prepare_sidearm_glb import add_sight, write_glb

# Source action, first/last frames, source facing (Blender world), and base color.
MODELS = {
    "Bear": ("bear", "metarigAction", 1, 193, (0,-1), "Image_0.png"),
    "Pig": ("black-pig", "Noesis Layer", 3003, 3023, (0,-1), "Albedo.jpg"),
    "Wolf": ("wolf-animated", "|IDLE", 1, 64, (1,0), "wolf123.png"),
    "Elk": ("realistic-animated-elk-3d-model", "RigRoot|Walk|", 1, 31, (0,-1), None),
    "Snake": ("snake-attack-animations-multiple", "new animation", 1, 65, (1,0), "Image_0.png"),
    "Rooster": ("chicken_rooster", "CHICKEN_|", 110, 125, (0,-1), "pollo_(2).png"),
    "Pigeon": ("pigeon", "Animation_pigeon.rig", 1, 179, (0,-1), "Image_0_0.png"),
    "Bluebird": ("eastern-blue-bird", "Animation_Armature", 2, 144, (0,-1), "diffuse_1.jpeg"),
    "Dove": ("mourning-dove", "headTilt", 0, 60, (0,-1), "MourningDoveFullComp_0.png"),
    "DoveFlight": ("mourning-dove-in-flight", "wingFlap", 0, 60, (0,-1), "MourningDoveFullComp_0.png"),
}


def import_model(folder, archive, temp):
    root = Path(temp) / archive
    with zipfile.ZipFile(folder / (archive + ".zip")) as package:
        package.extractall(root)
    source, = (root / "source").iterdir()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if source.suffix == ".blend":
        bpy.ops.wm.open_mainfile(filepath=str(source), load_ui=False)
    elif source.suffix == ".fbx":
        bpy.ops.import_scene.fbx(filepath=str(source))
    else:
        bpy.ops.import_scene.gltf(filepath=str(source))
    return root / "textures"


def texture(out, path, packed=None):
    with Image.open(io.BytesIO(packed.data) if packed else path) as image:
        image.thumbnail((1024,1024), Image.Resampling.LANCZOS)
        alpha = "A" in image.getbands() and image.getchannel("A").getextrema()[0] < 240
        encoded = io.BytesIO()
        if alpha:
            image.save(encoded, "PNG")
        else:
            image.convert("RGB").save(encoded, "JPEG", quality=88)
    idx = len(out.doc["textures"])
    out.doc["images"].append(dict(bufferView=out.view(encoded.getvalue()), mimeType="image/png" if alpha else "image/jpeg"))
    out.doc["textures"].append(dict(source=idx))
    out.doc["materials"].append(dict(name=path.stem, doubleSided=True, alphaMode="MASK" if alpha else "OPAQUE",
                                    pbrMetallicRoughness={"baseColorTexture":{"index":idx}, "roughnessFactor":.85, "metallicFactor":0}))
    return idx


def flying_bird(out, samples, donor, output):
    # Perched rigs lack articulated flight feathers. Place only the dove's
    # weighted wing surface on the species' body and sample its own plumage.
    import copy
    fly=copy.deepcopy(out)
    for p,pts in zip(fly.doc["meshes"][0]["primitives"],samples):
        ids=np.zeros((len(pts),4),int); ws=np.zeros_like(ids,float);ws[:,0]=1.
        p["attributes"].update(JOINTS_0=fly.attr(ids,"VEC4",5123),WEIGHTS_0=fly.attr(ws,"VEC4"))
    points=np.concatenate(samples)
    width=max(abs(points[:,2]));height=np.ptp(points[:,1])
    # All three perched sources have a single feather atlas. Sample along
    # the outer folded wing from shoulder to primary tips.
    source=out.doc["meshes"][0]["primitives"][0]
    uv=rows(out.doc,out.buf,source["attributes"]["TEXCOORD_0"])
    image=out.doc["images"][0]; view=out.doc["bufferViews"][image["bufferView"]]
    start=view["byteOffset"]
    bitmap=np.array(Image.open(io.BytesIO(out.buf[start:start+view["byteLength"]])).convert("RGB"))
    tree=cKDTree(samples[0])
    art,names,times,tracks=donor
    wing_bones=np.array([n.startswith(("shoulder","wing")) for n in names])
    factor=.83 if output.stem=="RoosterFlight" else 1.
    origin=np.array([.07,height*.63,0.])
    hinge=art["hinge"]
    transform=np.eye(4);transform[:3,:3]*=factor;transform[:3,3]=origin-factor*hinge
    for pts,normals,ids,weights,indices in art["parts"]:
        selected=wing_bones[ids]*weights
        faces=indices.reshape(-1,3)
        faces=faces[selected.sum(axis=1)[faces].mean(axis=1)>.58]
        if not len(faces):continue
        ix,remap=np.unique(faces,return_inverse=True)
        v=pts[ix];delta=v-hinge
        distance=np.hypot(delta[:,1],delta[:,2])
        reach=np.clip(distance,0,1)
        probe=np.column_stack((.14-.55*reach+delta[:,0]*.50,
                               height*(.65-.22*reach)+delta[:,0]*.32,
                               np.sign(delta[:,2])*width*(.85-.28*reach)))
        _,nearest=tree.query(probe)
        px=(uv[nearest]*[bitmap.shape[1],bitmap.shape[0]]).astype(int)%[bitmap.shape[1],bitmap.shape[0]]
        rgb=bitmap[px[:,1],px[:,0]]/255.
        linear=np.where(rgb<=.04045,rgb/12.92,((rgb+.055)/1.055)**2.4)
        color=np.column_stack((linear,np.ones(len(v))))
        attrs=dict(POSITION=fly.attr(delta*factor+origin,"VEC3"),NORMAL=fly.attr(normals[ix],"VEC3"),
                   COLOR_0=fly.attr(color,"VEC4"),JOINTS_0=fly.attr(ids[ix]+1,"VEC4",5123),WEIGHTS_0=fly.attr(weights[ix],"VEC4"))
        fly.doc["meshes"][0]["primitives"].append(dict(attributes=attrs,indices=fly.attr(remap,"SCALAR",5125),material=len(fly.doc["materials"])))
        fly.doc["materials"].append(dict(name="FlightFeathers",doubleSided=True,pbrMetallicRoughness={"metallicFactor":0,"roughnessFactor":.9}))
    transferred=transform@tracks@np.linalg.inv(transform)
    finish(fly,["Body",*names],times,[np.tile(np.eye(4),(len(times),1,1)),*transferred],output)


def animation(out, times, transforms):
    clip = dict(name="WildMove", channels=[], samplers=[])
    out.doc["animations"].append(clip)
    ti = out.attr(times, "SCALAR")
    for i, matrices in enumerate(transforms):
        q = Rotation.from_matrix(matrices[:,:3,:3]).as_quat()
        q[1:] *= np.where(np.sum(q[:-1]*q[1:],axis=1)<0,-1,1).cumprod()[:,None]
        for key, val, kind in (("translation",matrices[:,:3,3],"VEC3"),("rotation",q,"VEC4")):
            clip["channels"].append(dict(target=dict(node=i+2,path=key),sampler=len(clip["samplers"])))
            clip["samplers"].append(dict(input=ti,output=out.attr(val,kind)))


def finish(out, names, times, mats, dest):
    for name in names:
        idx=len(out.doc["nodes"])
        out.doc["nodes"][0]["children"].append(idx)
        out.doc["nodes"].append(dict(name=name))
    joints=list(range(2,2+len(names)))
    out.doc["skins"]=[dict(skeleton=0,joints=joints,inverseBindMatrices=out.attr(np.tile(np.eye(4),(len(names),1,1)),"MAT4"))]
    # These markers measure one normalized body length in the imported basis.
    for mark,point in (("AnimalBase",(0,0,0)),("AnimalNose",(1,0,0)),("AnimalUp",(0,1,0))):
        add_sight(out.doc,out.buf,2,mark,point)
    animation(out, times, mats)
    with tempfile.TemporaryDirectory() as tmp:
        path=Path(tmp)/"Animal.glb"
        write_glb(path,out.doc,out.buf)
        dest.write_bytes(lzma.compress(path.read_bytes()))


def bake(folder, output, temp, name, flap):
    archive, action, start, end, facing, color=MODELS[name]
    textures=import_model(folder,archive,temp)
    scene=bpy.context.scene
    rig=next(o for o in scene.objects if o.type=="ARMATURE" and o.name != "Armature.001")
    take=next(a for a in bpy.data.actions if action in a.name)
    rig.animation_data_create().action=take
    for track in rig.animation_data.nla_tracks: track.mute=True
    scene.frame_set(start)
    meshes=[o for o in scene.objects if o.type=="MESH" and o.data.materials
            and (o.find_armature() in (None,rig)) and not o.name.startswith("Icosphere")]
    if name=="Wolf": meshes=[next(o for o in meshes if o.name=="Plane.014")]
    if name=="Rooster":
        # FBX supplies Y-up bind vertices alongside a Z-up armature.
        for obj in meshes: obj.matrix_world = Matrix.Rotation(np.pi/2,4,'X') @ obj.matrix_world
        bpy.context.view_layer.update()
    graph=bpy.context.evaluated_depsgraph_get()
    parts=[(o,o.evaluated_get(graph)) for o in meshes]
    def world_pts(obj):
        pts=np.array([v.co[:] for v in obj.data.vertices])
        w=np.array(obj.matrix_world)
        return pts@w[:3,:3].T+w[:3,3]
    x,y=facing
    basis=np.array([[x,y,0],[0,0,1],[y,-x,0]])
    points=np.concatenate([world_pts(e) for _,e in parts])@basis.T
    low,high=points.min(0),points.max(0)
    frame=np.eye(4);frame[:3,:3]=basis/(high[0]-low[0])
    center=(high+low)*.5;center[1]=low[1]
    frame[:3,3]=-center/(high[0]-low[0])
    bones=sorted({g.name for obj,_ in parts for g in obj.vertex_groups if g.name in rig.pose.bones})
    rigid="RigHead" if name=="Elk" else rig.pose.bones[0].name
    if rigid not in bones:bones.append(rigid)
    def bone_matrices():
        return np.stack([frame@np.array(rig.matrix_world@rig.pose.bones[b].matrix) for b in bones])
    bind_inverse=np.linalg.inv(bone_matrices())
    out=Output(); mats={}; samples=[]
    for obj,e in parts:
        verts=world_pts(e)@frame[:3,:3].T+frame[:3,3]
        mesh=e.data; mesh.calc_loop_triangles()
        if len(mesh.vertices)!=len(obj.data.vertices):raise ValueError("Unexpected topology "+obj.name)
        vertex_groups={g.index:bones.index(g.name) for g in obj.vertex_groups if g.name in bones}
        ids=np.zeros((len(verts),4),int);ws=np.zeros((len(verts),4))
        for i,v in enumerate(obj.data.vertices):
            pairs=sorted(((g.weight,vertex_groups[g.group]) for g in v.groups if g.group in vertex_groups and g.weight>0),reverse=True)[:4] or [(1.,bones.index(rigid))]
            for j,(weight,joint) in enumerate(pairs):
                ws[i,j]=weight;ids[i,j]=joint
        ws/=ws.sum(axis=1)[:,None]
        normal_mat=np.linalg.inv(frame[:3,:3]@np.array(e.matrix_world)[:3,:3]).T
        normals=np.array([v.normal[:] for v in mesh.vertices])@normal_mat.T
        normals/=np.maximum(1e-9,np.linalg.norm(normals,axis=1)[:,None])
        uv=mesh.uv_layers.active
        for material in sorted({t.material_index for t in mesh.loop_triangles}):
            src=mesh.materials[material]
            tex=color
            if not tex:
                label=src.name.lower()
                patterns={"chifre":"*lowr*ab.png","body":"*uppr*ab*","eye":"*teef*ab.png","head":"*head*ab*"}
                tex=next(textures.glob(patterns[label])).name
            packed=None
            if src and src.use_nodes:
                shader=next((n for n in src.node_tree.nodes if n.type=="BSDF_PRINCIPLED"),None)
                links=shader.inputs["Base Color"].links if shader else []
                if links:
                    img=getattr(links[0].from_node,"image",None)
                    if img: packed=img.packed_file
            if tex not in mats:mats[tex]=texture(out,textures/tex,packed)
            corners=[(v,*uv.data[l].uv) if uv else (v,0,0) for t in mesh.loop_triangles if t.material_index==material for v,l in zip(t.vertices,t.loops)]
            unique,indices=np.unique(corners,axis=0,return_inverse=True); vi=unique[:,0].astype(int)
            coords=unique[:,1:].copy();coords[:,1]=1.-coords[:,1]
            attr=dict(POSITION=out.attr(verts[vi],"VEC3"),NORMAL=out.attr(normals[vi],"VEC3"),TEXCOORD_0=out.attr(coords,"VEC2"),JOINTS_0=out.attr(ids[vi],"VEC4",5123),WEIGHTS_0=out.attr(ws[vi],"VEC4"))
            out.doc["meshes"][0]["primitives"].append(dict(attributes=attr,indices=out.attr(indices,"SCALAR",5125),material=mats[tex]))
            samples.append(verts[vi])
    frames=np.unique(np.r_[np.arange(start,end,2),end])
    # The actor moves and turns in gameplay. Strip the exported travel from
    # forward-moving tracks so the mesh stays with its collision and harvest prompt.
    root_bone={"Elk":"RigPelvis", "Pig":"COG","Rooster":"CHICKEN_-Pelvis"}.get(name)
    def location(bone):
        return (frame@np.array([*(rig.matrix_world@rig.pose.bones[bone].head),1.]))[:3]
    origin=location(root_bone) if root_bone else None
    transforms=[]
    for f in frames:
        scene.frame_set(int(f))
        matrices=bone_matrices()@bind_inverse
        if root_bone:
            travel=location(root_bone)-origin
            matrices[:,0,3]-=travel[0]
            matrices[:,2,3]-=travel[2]
        if name=="Wolf":
            # The wolf has idle, feeding and vocal takes. Layer a diagonal
            # trot onto the idle skeleton for its moving wildlife actor.
            phase=(f-start)/(end-start)*4*np.pi
            for leg in ("front_thigh.L","front_thigh.R","thigh.L","thigh.R"):
                joint=rig.pose.bones[leg]
                sign=1 if leg in ("front_thigh.L","thigh.R") else -1
                rot=Rotation.from_rotvec([0,0,sign*.36*np.sin(phase)]).as_matrix()
                hinge=location(leg)
                pivot=np.eye(4);pivot[:3,:3]=rot;pivot[:3,3]=hinge-rot@hinge
                chain={leg,*(b.name for b in joint.children_recursive)}
                for j,bone in enumerate(bones):
                    if bone in chain:matrices[j]=pivot@matrices[j]
        transforms.append(matrices)
    times=(frames-start)*scene.render.fps_base/scene.render.fps
    if name=="Snake":
        # The snake source is an attack montage. Return to the first pose
        # continuously before its movement clip loops.
        transforms+=transforms[-2::-1]
        times=np.r_[times,2*times[-1]-times[-2::-1]]
    tracks=np.array(transforms).transpose(1,0,2,3)
    if name=="DoveFlight":
        joint=rig.pose.bones["shoulder_l"]
        hinge=frame@np.array([*(rig.matrix_world@joint.bone.head_local),1.])
        art=dict(hinge=hinge[:3],parts=[])
        for p in out.doc["meshes"][0]["primitives"]:
            a=p["attributes"]
            art["parts"].append([rows(out.doc,out.buf,a[k]) for k in ("POSITION","NORMAL","JOINTS_0","WEIGHTS_0")]+[rows(out.doc,out.buf,p["indices"])])
        flap["donor"]=(art,bones,times,tracks)
    if name in ("Pigeon","Bluebird","Rooster"):
        flying_bird(out,samples,flap["donor"],output/(name+"Flight.xz"))
    finish(out,bones,times,tracks,output/(name+".xz"))


if __name__=="__main__":
    folder,output=map(Path,sys.argv[sys.argv.index("--")+1:])
    output.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory() as temp:
        flap={}
        for name in ("DoveFlight",*(n for n in MODELS if n!="DoveFlight")):
            bake(folder,output,temp,name,flap)
            print("Baked",name,flush=True)
