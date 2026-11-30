"""Flowing whitewater and exposed Open World Demo rock at the two upstream bedrock steps."""
import hashlib
import math
import random

import unreal

from fab_biomes import catalog
from regional_relief import cascades

PACKAGE = "/Game/Art/Crossroads/World/Biomes/Falls"


def kite_stone(fallback):
    # Read registry metadata first. Loading a Kite tree can synchronously rebuild a very large mesh.
    entries = [a for a in catalog("/Game/KiteDemo","StaticMesh")
               if any(token in str(a.asset_name).lower() for token in ("rock","boulder","cliff","scree"))
               and not any(token in str(a.package_name).lower() for token in
                           ("tree","branch","stump","trunk","billboard","imposter","lod","preview"))]
    entries.sort(key=lambda a:("river" not in str(a.asset_name).lower(),"rock" not in str(a.asset_name).lower(),
                               str(a.asset_name)))
    if entries:
        mesh = entries[0].get_asset()
        if mesh and mesh.get_bounding_box().max.z>mesh.get_bounding_box().min.z:
            unreal.log(f"Crossroads: waterfall ledges and erratics use {mesh.get_path_name()}")
            return mesh
    unreal.log_warning("Crossroads: no KiteDemo rock found; using the regional boulder at the falls.")
    return fallback


def foam_material(assets):
    name = "M_CrossroadsCascadeFoam_1"
    path = PACKAGE+"/"+name
    if assets.does_asset_exist(path):
        return assets.load_asset(path)
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name,PACKAGE,unreal.Material,unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode",unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided",True)
    lib = unreal.MaterialEditingLibrary
    uv = lib.create_material_expression(mat,unreal.MaterialExpressionTextureCoordinate)
    time = lib.create_material_expression(mat,unreal.MaterialExpressionTime)
    foam = lib.create_material_expression(mat,unreal.MaterialExpressionCustom)
    pins = []
    for label in ("UV","T"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name",unreal.Name(label))
        pins.append(pin)
    foam.set_editor_property("inputs",pins)
    foam.set_editor_property("output_type",unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    foam.set_editor_property("code","""
        float u=UV.x, v=UV.y;
        float t=v*11.-T*2.8;
        float strands=sin(u*119.+sin(t+u*17.))+0.5*sin(221.*u-t*1.7);
        float froth=smoothstep(.24,.85,v)*(.4+.6*pow(sin(38.*u+t)*.5+.5,2.));
        return saturate(.23+.32*strands+froth)*smoothstep(0.,.10,min(u,1.-u))
              *smoothstep(0.,.10,v)*(1.-smoothstep(.75,1.,v));
    """)
    tint = lib.create_material_expression(mat,unreal.MaterialExpressionConstant3Vector)
    tint.set_editor_property("constant",unreal.LinearColor(.61,.78,.78,1))
    if not all((lib.connect_material_expressions(uv,"",foam,"UV"),lib.connect_material_expressions(time,"",foam,"T"),
                lib.connect_material_property(foam,"",unreal.MaterialProperty.MP_OPACITY),
                lib.connect_material_property(tint,"",unreal.MaterialProperty.MP_BASE_COLOR))):
        raise RuntimeError("Could not wire cascade foam material")
    lib.recompile_material(mat)
    if not assets.save_loaded_asset(mat):
        raise RuntimeError("Could not save cascade foam")
    return mat


def place_falls(plan, height, world, managed, assets, rock):
    mat = foam_material(assets)
    box = rock.get_bounding_box()
    for f in cascades(plan):
        def xy(along, side):
            return (f["x"]+along*f["dx"]-side*f["dy"], f["y"]+along*f["dy"]+side*f["dx"])
        def surface(along):
            return height(*xy(along,0))+2.4
        lip, toe = surface(-5),surface(6)
        if lip-toe < 2:
            raise RuntimeError(f"Landscape readback has no waterfall step at {f['id']} ({lip-toe:.2f} m)")
        origin = world((*xy(0,0),toe))
        verts,uv,idx = [],[],[]
        # Follow the native channel at either end, then carry a falling sheet off the bedrock lip.
        profile = [(-7,surface(-7)+.08,.0),(-3,lip+.15,.12),(0,lip+.08,.22),
                   (2.5,lip-.18*(lip-toe),.37),(4,.5*(lip+toe),.52),(6,toe+.25,.72),
                   (9,surface(9)+.18,.87),(15,surface(15)+.08,1.)]
        for j,(along,level,v) in enumerate(profile):
            for i in range(17):
                u=i/16
                side=(2*u-1)*f["half"]*(.85+.25*v)
                x,y=xy(along+.35*math.sin(u*14),side)
                verts.append(world((x,y,level+.07*math.cos(u*18+v*6)))-origin)
                uv.append(unreal.Vector2D(u,v))
                if j and i:
                    k=j*17+i
                    idx.extend((k-18,k-1,k,k-18,k,k-17))
        digest=hashlib.sha256(repr([(round(v.x,2),round(v.y,2),round(v.z,2)) for v in verts]).encode()).hexdigest()[:12]
        path=PACKAGE+"/SM_"+f["id"].replace("-","_")+"_"+digest
        mesh=assets.load_asset(path) if assets.does_asset_exist(path) else None
        if not mesh:
            mesh=unreal.CrossroadsWorldBake.create_road_mesh(path,verts,uv,idx,mat)
            if not mesh or not assets.save_loaded_asset(mesh):
                raise RuntimeError("Could not save "+path)
        actor=managed(f["id"],unreal.StaticMeshActor,origin,"Waterfall - "+f["river"])
        actor.static_mesh_component.set_static_mesh(mesh)
        actor.static_mesh_component.set_collision_profile_name("NoCollision")
        actor.static_mesh_component.set_editor_property("cast_shadow",False)
        rng=random.Random(f["id"])
        for i in range(12):
            along=rng.uniform(-15,18)
            side=(-1 if i%2 else 1)*(f["half"]+rng.uniform(-1,5))
            x,y=xy(along,side)
            scale=rng.uniform(2.5,6)*100/max(1,box.max.x-box.min.x,box.max.y-box.min.y)
            base=height(x,y)-scale*(box.min.z+.18*(box.max.z-box.min.z))/100
            actor=managed(f["id"]+"_rock_"+str(i),unreal.StaticMeshActor,world((x,y,base)),"Waterfall bank - "+f["river"])
            actor.static_mesh_component.set_static_mesh(rock)
            actor.static_mesh_component.set_collision_profile_name("BlockAll")
            actor.set_actor_scale3d(unreal.Vector(scale,scale,scale))
            actor.set_actor_rotation(unreal.Rotator(yaw=rng.uniform(-180,180)),False)
