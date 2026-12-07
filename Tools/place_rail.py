"""Bake the underground level and paired, single-player metro access points."""
from collections import defaultdict
from pathlib import Path
import math
import os
import re
import runpy

import unreal

LEVEL = "/Game/Maps/L_CrossroadsMetro"
REGION = "/Game/Maps/L_CrossroadsRelief"


def pack_roots(project):
    content=project/"Content"
    matches=[]
    for parent,folders,_ in os.walk(content):
        for folder in folders[:]:
            normalized=re.sub("[^a-z0-9]","",folder.lower())
            if any(s in normalized for s in ("subway","metro","undergroundtunnel")):
                matches.append((Path(parent)/folder).relative_to(content).as_posix())
                folders.remove(folder)
            elif folder.startswith("__"):
                folders.remove(folder)
    return sorted(matches)


def access_layout(metro, floor):
    """Surface/underground interaction locations and distinct clear arrival pads."""
    ports = []
    for stop in metro["stops"].values():
        x,y = stop["xy"]
        surface = stop["surface"]
        top = surface-6
        flights = math.ceil((top-floor)/3)
        end = -4 if flights%2 else -13
        stop.update(flights=flights, top=top, stair_end=end)
        for kind, sx, ux, uy, uz, land_x, land_y in (
                ("Lift",3,9,10,floor+.36,9,8.7),
                ("Stairs",-3,end,-9.5,top,end,-8.3)):
            ports.append(dict(id=stop["id"]+kind, kind=kind, name=stop["label"],
                              surface=(x+sx,y+1,surface+.12), street=(x+sx,y-.6,surface+.12),
                              lower=(x+ux,y+uy,uz), platform=(x+land_x,y+land_y,uz)))
    for hatch in metro["hatches"]:
        x,y = hatch["xy"]
        z=hatch["surface"]
        ports.append(dict(id=hatch["id"],kind="Ladder",name="Wastewater outfall" if hatch["leg"]=="sewer" else "Service hatch",
                          surface=(x,y,z),street=(x,y-1.05,z),
                          lower=(x,y,floor),platform=(x,y-1.05,floor)))
    return ports


def access_actor(actor, port, upper, to_world, metal):
    ladder = port["kind"]=="Ladder"
    shape = "/Engine/BasicShapes/Cylinder" if upper and ladder else "/Engine/BasicShapes/Cube"
    comp=actor.get_component_by_class(unreal.StaticMeshComponent)
    comp.set_static_mesh(unreal.load_asset(shape))
    comp.set_material(0,metal)
    comp.set_collision_profile_name("BlockAll")
    actor.set_actor_scale3d(unreal.Vector(1,1,.09) if upper and ladder else
                            unreal.Vector(1.05,.22,1.85))
    actor.set_editor_property("entrance",upper)
    actor.set_editor_property("arrival",to_world(*(port["platform"] if upper else port["street"])))
    direction = "Descend" if upper else "Ascend"
    actor.set_editor_property("access_label", f"{direction} · {port['name']} · {port['kind']}")


def surface_entries(ports, spawn, box, sign, palette, to_world):
    cls=unreal.load_class(None,"/Script/Survival.SurvivalMetroAccess")
    for port in ports:
        key="CrossroadsMetroEntrance_"+port["id"]
        x,y,z=port["surface"]
        ladder=port["kind"]=="Ladder"
        spawn(cls,key,port["name"]+" "+port["kind"],x,y,z+(.035 if ladder else .925),
              lambda actor: access_actor(actor,port,True,to_world,palette["dark_trim"]),
              relocate=True,reconfigure=True)
        if ladder:
            continue
        # Open-front street pavilion, with separate lift and stair doors under one canopy.
        box(key+"_pad","Metro entrance landing",x,y-.7,z-.45,5.7,4,.45,material=palette["concrete"])
        box(key+"_roof","Metro entrance canopy",x,y-.7,z+2.7,5.85,4,.24,material=palette["petrol"])
        for side in (-1,1):
            box(key+f"_post{side}","Station canopy support",x+side*2.65,y-2.45,z,.16,.16,2.7,material=palette["dark_trim"])
        box(key+"_rear","Metro entrance rear wall",x,y+.24,z,5.7,.25,2.7,material=palette["concrete"])
        sign(key+"_sign",port["name"].upper()+"  /  "+port["kind"].upper(),x,y-2.73,z+2.63,size=24)


def bake_level(project, metro, floor, ports, to_world, material_paths, crate_path, engine_path, mine_path):
    levels=unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actors=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    assets=unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if not unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True,True):
        raise RuntimeError("Could not save surface before loading metro")
    if not (levels.load_level(LEVEL) if assets.does_asset_exist(LEVEL) else levels.new_level(LEVEL,False)):
        raise RuntimeError("Could not open metro level")
    try:
        for actor in actors.get_all_level_actors():
            if actor.actor_has_tag("CrossroadsMetroGenerated"):
                actors.destroy_actor(actor)
        palette={k:unreal.load_asset(v) for k,v in material_paths.items()}
        cube=unreal.load_asset("/Engine/BasicShapes/Cube")
        facade=unreal.load_class(None,"/Script/Survival.SurvivalFacade")
        batches=defaultdict(list)
        def spawn(cls,label,x,y,z,tags=()):
            actor=actors.spawn_actor_from_class(cls,to_world(x,y,z))
            if not actor:
                raise RuntimeError(f"Could not place {label}")
            actor.set_actor_label(label)
            actor.set_editor_property("tags",[unreal.Name(t) for t in (*tags,"CrossroadsMetroGenerated")])
            return actor
        def box(x,y,z,w,d,h,finish="concrete",yaw=0):
            # Group by 96 m cell and surface to keep culling bounds local.
            cell=(math.floor(x/96)*96,math.floor(y/96)*96)
            local=unreal.Vector((x-cell[0])*100,(cell[1]-y)*100,(z+h/2-floor)*100)
            batches[cell,finish].append(unreal.Transform(local,unreal.Rotator(yaw=-yaw),unreal.Vector(w,d,h)))
        def beam(a,b,offset,z,width,height,finish,overlap=0):
            dx,dy=b[0]-a[0],b[1]-a[1]
            length=math.hypot(dx,dy)
            box((a[0]+b[0])/2-dy/length*offset,(a[1]+b[1])/2+dx/length*offset,z,
                length+overlap,width,height,finish,math.degrees(math.atan2(dy,dx)))
        # The volume lives in the streamed metro level and unloads on returning to the street.
        exposure=spawn(unreal.PostProcessVolume,"Metro dark adaptation",0,0,floor)
        exposure.set_editor_property("unbound",True)
        exposure.set_editor_property("priority",210)
        settings=exposure.get_editor_property("settings")
        for prop,value in (("auto_exposure_bias",-1.5),("auto_exposure_min_brightness",.5)):
            settings.set_editor_property("override_"+prop,True)
            settings.set_editor_property(prop,value)
        exposure.set_editor_property("settings",settings)

        for role,color in (("red_lens",(1.6,.025,.006)),("amber_lens",(1.4,.24,.008))):
            directory="/Game/Art/Crossroads/Metro"
            name="M_Metro_"+role
            path=directory+"/"+name
            mat=assets.load_asset(path) if assets.does_asset_exist(path) else None
            if not mat:
                mat=unreal.AssetToolsHelpers.get_asset_tools().create_asset(name,directory,unreal.Material,unreal.MaterialFactoryNew())
                editing=unreal.MaterialEditingLibrary
                lens=editing.create_material_expression(mat,unreal.MaterialExpressionConstant3Vector)
                lens.set_editor_property("constant",unreal.LinearColor(*color,1))
                editing.connect_material_property(lens,"",unreal.MaterialProperty.MP_EMISSIVE_COLOR)
                editing.recompile_material(mat)
                if not assets.save_loaded_asset(mat):
                    raise RuntimeError("Could not save metro emergency lens")
            palette[role]=mat
        def light(x,y,z,bright=False):
            lamp=spawn(unreal.PointLight,"Metro emergency light",x,y,z)
            comp=lamp.get_component_by_class(unreal.PointLightComponent)
            comp.set_mobility(unreal.ComponentMobility.MOVABLE)
            comp.set_light_color(unreal.LinearColor(1,.18 if bright else .018,.003,1))
            comp.set_editor_property("cast_shadows",True)
            comp.set_editor_property("intensity_units",unreal.LightUnits.CANDELAS)
            comp.set_editor_property("attenuation_radius",680 if bright else 440)
            comp.set_editor_property("intensity",18 if bright else 9)
            box(x,y,z+.22,.45,.23,.13,"dark_trim")
            box(x,y,z+.14,.34,.17,.08,"amber_lens" if bright else "red_lens")
        def marker(tag,x,y):
            spawn(unreal.TargetPoint,"Metro encounter",x,y,floor+1.05,(tag,"EnemyEncounter","MetroEncounter"))
        def cache(tag,x,y,name="Metro maintenance case",profile="BUILDING",chance=65,base=floor,**contents):
            actor=spawn(unreal.load_class(None,"/Script/Survival.SurvivalSupplyCrate"),name,
                        x,y,base+.45,(tag,))
            actor.set_editor_property("loot_name",name)
            actor.set_editor_property("loot_profile",getattr(unreal.SurvivalLootProfile,profile))
            actor.set_editor_property("spawn_chance_percent",chance)
            actor.set_editor_property("timber_amount",0)
            actor.set_editor_property("stone_amount",0)
            comp=actor.get_component_by_class(unreal.StaticMeshComponent)
            for key,value in contents.items():
                actor.set_editor_property(key,value)
            mesh=unreal.load_asset(crate_path)
            comp.set_static_mesh(mesh)
            bounds=mesh.get_bounding_box()
            dims=bounds.max-bounds.min
            scale=unreal.Vector(85/dims.x,60/dims.y,65/dims.z)
            actor.set_actor_scale3d(scale)
            actor.set_actor_location(to_world(x,y,base+.325)-(bounds.max+bounds.min)*.5*scale,False,False)
        def sign(label,x,y,z):
            actor=spawn(unreal.TextRenderActor,label,x,y,z)
            text=actor.get_component_by_class(unreal.TextRenderComponent)
            text.set_text(label)
            text.set_world_size(32)

        # Fab detail meshes retain their authored materials. Structural collision belongs to the tunnel.
        registry=unreal.AssetRegistryHelpers.get_asset_registry()
        props={}
        track_tiles=defaultdict(list)
        for root in pack_roots(project):
            path="/Game/"+root
            registry.scan_paths_synchronous([path],True)
            for entry in sorted(registry.get_assets_by_path(path,recursive=True),key=lambda e:str(e.package_name)):
                if str(entry.asset_class_path.asset_name)!="StaticMesh":
                    continue
                name=str(entry.asset_name).lower()
                if ("track" not in props and re.search(r"rail|track",name)
                        and not re.search(r"curve|turn|switch|broken|railing|handrail|stairs|wagon",name)):
                    mesh=entry.get_asset()
                    bounds=mesh.get_bounding_box()
                    size=bounds.max-bounds.min
                    if 135<=min(size.x,size.y)<=380 and 250<=max(size.x,size.y)<=1800 and 5<=size.z<=65:
                        props["track"]=mesh
                for role,pattern in (("panel","panel|switchboard"),("vent","vent|duct"),("pipe","pipe.*straight|straight.*pipe"),("generator","generator"),("engine","locomotive|work.?train|technical.?train")):
                    if role not in props and re.search(pattern,str(entry.asset_name),re.I):
                        mesh=entry.get_asset()
                        bounds=mesh.get_bounding_box()
                        size=bounds.max-bounds.min
                        if min(size.x,size.y,size.z)>1:
                            props[role]=mesh
        unreal.log("Crossroads metro detail meshes: "+str({role:mesh.get_name() for role,mesh in props.items()}))
        def detail(role,x,y,z,max_size):
            mesh=props.get(role)
            if not mesh:
                return
            actor=spawn(unreal.StaticMeshActor,"Metro "+role,x,y,z)
            comp=actor.get_component_by_class(unreal.StaticMeshComponent)
            comp.set_static_mesh(mesh)
            comp.set_collision_profile_name("NoCollision")
            bounds=mesh.get_bounding_box()
            size=bounds.max-bounds.min
            scale=min(2,max_size*100/max(size.x,size.y,size.z))
            actor.set_actor_scale3d(unreal.Vector(scale,scale,scale))
            center=(bounds.max+bounds.min)*.5
            actor.set_actor_location(to_world(x,y,z)-unreal.Vector(center.x,center.y,bounds.min.z)*scale,False,False)

        def fitted_prop(label,mesh_path,x,y,z,size,yaw=0,finish=None):
            actor=spawn(unreal.StaticMeshActor,label,x,y,z)
            comp=actor.get_component_by_class(unreal.StaticMeshComponent)
            mesh=unreal.load_asset(mesh_path)
            bounds=mesh.get_bounding_box()
            dims=bounds.max-bounds.min
            long_x=dims.x>=dims.y
            scale=unreal.Vector((size[0] if long_x else size[1])*100/dims.x,
                                (size[1] if long_x else size[0])*100/dims.y,size[2]*100/dims.z)
            rot=unreal.Rotator(yaw=-yaw-(0 if long_x else 90))
            center=(bounds.max+bounds.min)*.5
            bias=unreal.MathLibrary.transform_location(unreal.Transform(unreal.Vector(),rot,scale),
                                                       unreal.Vector(center.x,center.y,bounds.min.z))
            comp.set_static_mesh(mesh)
            comp.set_collision_profile_name("BlockAll")
            if finish:
                comp.set_material(0,palette[finish])
            actor.set_actor_scale3d(scale)
            actor.set_actor_location_and_rotation(to_world(x,y,z)-bias,rot,False,False)

        routes=runpy.run_path(str(project/"Tools"/"metro_yard_layout.py"))["yard_routes"]()
        def yard(x,y,end):
            angle=90 if end=="N" else 180
            u,v=(0,1) if end=="N" else (-1,0)
            def point(s,t):
                return x+u*s-v*t,y+v*s+u*t
            def part(s,t,z,w,d,h,material="concrete"):
                box(*point(s,t),floor+z,w,d,h,material,angle)
            for z in (-.35,5.8):
                part(58,0,z,84,53,.35)
            for t in (-26.5,26.5):
                part(58,t,0,84,.35,5.8)
            part(100,0,0,.35,53,5.8)
            for t in (-15.25,15.25):
                part(16,t,0,.35,22.5,5.8)
            for path in routes:
                for a,b in zip(path,path[1:]):
                    left,right=point(*a),point(*b)
                    for off in (-.72,.72):
                        beam(left,right,off,floor,.10,.15,"dark_trim",.04)
                    count=math.ceil(math.dist(a,b)/.9)
                    for j in range(count):
                        f=(j+.5)/count
                        s,t=(a[k]+(b[k]-a[k])*f for k in (0,1))
                        box(*point(s,t),floor,.18,2.15,.07,"timber",
                            angle+math.degrees(math.atan2(b[1]-a[1],b[0]-a[0])))
            for s in (30,44):
                part(s,2,.05,.75,.44,.42,"traffic")
            for t in (0,6):
                part(89,t,.15,.5,2.7,.75,"traffic")
            part(76,9,0,23,3,.36)
            part(76,3,4.65,26,15,.23,"petrol")
            for s in (64,76,88):
                for t in (-3.6,9.7):
                    part(s,t,0,.28,.28,4.65,"dark_trim")
            locomotive=props["engine"].get_path_name() if "engine" in props else engine_path
            if locomotive:
                fitted_prop("Laid-up locomotive",locomotive,*point(77,6),floor+.15,(13,2.7,3.5),angle)
            else:
                for bogie in (73,81):
                    part(bogie,6,.15,2.2,1.7,.68,"dark_trim")
                part(77,6,.83,12,2.65,.42,"dark_trim")
                part(75.5,6,1.25,7,1.85,1.52,"petrol")
                part(80.2,6,1.25,2.6,2.4,2.12,"petrol")
                part(80.2,6,3.37,3,2.65,.18,"dark_trim")
            sign("TRACTION DEPOT   /   STABLING 01–02",*point(71,10),floor+2)
            light(*point(76,9),floor+3.6,True)
            light(*point(34,-3),floor+2.5)

        def cordon(x,y):
            base=floor+.36
            for row,count in enumerate((6,5,3)):
                for j in range(count):
                    fitted_prop("Worn sandbag","/Engine/BasicShapes/Sphere",x-12+j*.75+row*.32,
                                y+5.4,base+row*.19,(.91,.51,.29),j%3*3,"linen")
            for dx,dy,angle in ((-12,9,12),(-7.2,11.5,-38)):
                box(x+dx,y+dy,base,2.35,.48,.86,"timber",angle)
                box(x+dx,y+dy,base+.87,2.45,.53,.12,"traffic",angle)
            for dx,dy in ((-13,12.6),(-12.4,12.9)):
                fitted_prop("Abandoned mine casing",mine_path,x+dx,y+dy,base,(.44,.44,.10))
            box(x-5,y+12,base,1.85,.7,.35,"linen",8)
            sign("CENTRAL CORDON  /  AID POST",x-13,y+9,base+1.55)
            sign("HOLDING ROOM LOST  /  FALL BACK",x-6,y+12,base+1.2)
            cache("CrossroadsMetro_CentralAid",x-9,y+10,"Resistance first aid case","AUTHORED",100,
                  base,bandage_amount=3,cloth_amount=2,water_amount=1)
            cache("CrossroadsMetro_CentralLocker",x-5,y+14,"Cordon sidearm locker","AUTHORED",100,
                  base,contains_sidearm=True)
            marker("CrossroadsMetro_CentralOverrun",x+6,y-12)
            light(x-10,y+8,base+2.5)

        def sewer_gallery(sewer):
            gx=sewer["gallery_x"]
            (x1,y1),(x2,y2)=[gate["xy"] for gate in sewer["gates"]]
            px,py=sewer["outlet"]
            lo,hi=y1-2.2,y2+2.2
            if not (lo+3<py<hi-3 and px>gx+4):
                raise ValueError("Wastewater outfall must adjoin the eastern gallery wall")
            def slab(x,y,w,d,h,z,finish="concrete"):
                box(x,y,floor+z,w,d,h,finish)
            slab(gx,(lo+hi)/2,4.2,hi-lo,.3,-.3)
            slab(gx,(lo+hi)/2,4.2,hi-lo,.24,2.65)
            slab(gx-.64,(lo+hi)/2,1.15,hi-lo,.035,0,"petrol")
            for y in (lo,hi):
                slab(gx,y,4.2,.25,2.65,0)
            for x,cuts in ((gx-2,[y1,y2]),(gx+2,[py])):
                left=lo
                for right in cuts+[hi+1.3]:
                    span=right-1.3-left
                    if span>0:
                        slab(x,left+span/2,.24,span,2.65,0)
                    left=right+1.3
            # A raised grate leaves 1.36 m of headroom at each connection to the railway.
            for x,y in ((x1,y1),(x2,y2)):
                start,end=x-.24,gx-2
                span=end-start
                mid=(start+end)/2
                slab(mid,y,span,2.65,.25,-.25)
                throat=min(3.2,span/2)
                slab(start+throat/2,y,throat,2.65,.25,1.36)
                slab((start+throat+end)/2,y,span-throat,2.65,.25,2.65)
                for side in (-1,1):
                    slab(mid,y+side*1.3,span,.16,2.65,0)
                for j in range(7):
                    slab(start+1,y+(j-3)*.36,.08,.055,1.2,1.37,"dark_trim")
                light(end+1,y,floor+2.2)
            start,end=gx+2,px+2
            mid=(start+end)/2
            for z in (-.28,2.65):
                slab(mid,py,end-start,3.15,.28,z)
            for side in (-1,1):
                slab(mid,py+side*1.55,end-start,.22,2.65,0)
            slab(end,py,.22,3.15,2.65,0)
            for pos in range(math.ceil(start+22),math.floor(end),22):
                slab(pos,py+1.28,.19,.2,2.45,.04,"dark_trim")
                if (pos-math.ceil(start+22))%88==0:
                    light(pos,py+1.2,floor+2.1)
            sign("OUTFALL  /  WASTEWATER WORKS",gx,py,floor+1.7)
            light(px,py+1,floor+2.1,True)

        sewer=metro["sewer"]
        sewer_gallery(sewer)
        gates={gate["segment"]:gate for gate in sewer["gates"]}
        connections=defaultdict(set)
        for leg in metro["legs"]:
            ns=leg["line"]=="North–South"
            connections[leg["start"]].add("N" if ns else "E")
            connections[leg["end"]].add("S" if ns else "W")
            hatches={h["segment"]:h for h in metro["hatches"] if h["leg"]==leg["id"]}
            for i,(a,b) in enumerate(zip(leg["path"],leg["path"][1:])):
                beam(a,b,0,floor-.35,8.3,.35,"concrete",.3)
                beam(a,b,0,floor+5,8.3,.35,"concrete",.3)
                dx,dy=b[0]-a[0],b[1]-a[1]
                length=math.hypot(dx,dy)
                yaw=math.degrees(math.atan2(dy,dx))
                if "track" in props:
                    mesh=props["track"]
                    bounds=mesh.get_bounding_box()
                    size=bounds.max-bounds.min
                    count=max(1,round(100*length/max(size.x,size.y)))
                    factor=100*length/count/max(size.x,size.y)
                    along_x=size.x>=size.y
                    rot=unreal.Rotator(yaw=-yaw-(0 if along_x else 90))
                    scale=unreal.Vector(factor if along_x else 1,1 if along_x else factor,1)
                    pivot=(bounds.min+bounds.max)*.5
                    bias=unreal.MathLibrary.transform_location(unreal.Transform(unreal.Vector(),rot,scale),
                                                               unreal.Vector(pivot.x,pivot.y,bounds.min.z))
                    cell=(math.floor(a[0]/96)*96,math.floor(a[1]/96)*96)
                    for j in range(count):
                        t=(j+.5)/count
                        pos=unreal.Vector(100*(a[0]+dx*t-cell[0]),100*(cell[1]-a[1]-dy*t),0)
                        track_tiles[cell].append(unreal.Transform(pos-bias,rot,scale))
                else:
                    for ofs in (-.72,.72):
                        beam(a,b,ofs,floor,.095,.15,"dark_trim",.04)
                    for j in range(math.ceil(length/.85)):
                        t=(j+.5)/math.ceil(length/.85)
                        box(a[0]+dx*t,a[1]+dy*t,floor,2.15,.18,.07,"timber",yaw+90)
                hatch=hatches.get(i)
                for side in (-1,1):
                    if side==-1 and leg["id"]==sewer["leg"] and i in gates:
                        # Open a portal at the midpoint of this section's east wall.
                        mid=((a[0]+b[0])/2,(a[1]+b[1])/2)
                        for start,end in ((a,(mid[0]-dx/length*1.7,mid[1]-dy/length*1.7)),
                                          ((mid[0]+dx/length*1.7,mid[1]+dy/length*1.7),b)):
                            beam(start,end,-4,floor,.3,5,"concrete",.12)
                        box(*gates[i]["xy"],floor+1.36,3.5,.32,3.64,"concrete",yaw)
                        continue
                    if hatch:
                        rx,ry=hatch["rail_xy"]; hx,hy=hatch["xy"]
                        reach=math.hypot(hx-rx,hy-ry)
                        if reach>4 and ((hx-rx)*(-dy)+(hy-ry)*dx)*side>0:
                            # Door in the sidewall and an enclosed service passage to the ladder.
                            for left,right in ((a,(rx-dx/length*1.6,ry-dy/length*1.6)),
                                               ((rx+dx/length*1.6,ry+dy/length*1.6),b)):
                                if (right[0]-left[0])*dx+(right[1]-left[1])*dy>0:
                                    beam(left,right,side*4,floor,.3,5,"concrete",.08)
                            near=(rx+(hx-rx)*3.85/reach, ry+(hy-ry)*3.85/reach)
                            far=(hx+(hx-rx)*1.5/reach,hy+(hy-ry)*1.5/reach)
                            for z in (floor-.25,floor+3):
                                beam(near,far,0,z,3.2,.25,"concrete",.2)
                            for wall in (-1.5,1.5):
                                beam(near,far,wall,floor,.2,3,"concrete")
                            box(*far,floor,3.2,.25,3,"concrete",yaw)
                            continue
                    beam(a,b,side*4,floor,.3,5,"concrete",.15)
                # Lining ribs and service bands mark distance in the long dark stretches.
                for side in (-1,1):
                    cx=a[0]-side*dy/length*3.78
                    cy=a[1]+side*dx/length*3.78
                    box(cx,cy,floor,.23,.25,4.75,"dark_trim",yaw)
                box(a[0],a[1],floor+4.75,.25,7.8,.24,"dark_trim",yaw)
                if i%9==4:
                    light(a[0]-dy/length*3.48,a[1]+dx/length*3.48,floor+2.4)
                if i%16==8:
                    marker(f"CrossroadsMetro_{leg['id']}_patrol_{i}",a[0],a[1])
                if i%40==19:
                    cache(f"CrossroadsMetro_{leg['id']}_case_{i}",a[0]-dy/length*2.8,a[1]+dx/length*2.8)
                if i%11==5:
                    detail("pipe",a[0]-dy/length*3.65,a[1]+dx/length*3.65,floor+2.7,3)
        for stop in metro["stops"].values():
            x,y=stop["xy"]
            sides=connections[stop["id"]]
            box(x,y,floor-.4,32,32,.4)
            # Leave the shaft open through the station roof (-15..-2, -13..-6).
            for left,right,bottom,top in ((-16,16,-16,-13),(-16,16,-6,16),(-16,-15,-13,-6),(-2,16,-13,-6)):
                box(x+(left+right)/2,y+(bottom+top)/2,floor+6,right-left,top-bottom,.3)
            depot=stop["id"] in ("mall","west-factory")
            yard_end={"mall":"N","west-factory":"W"}.get(stop["id"])
            for side in ("N","S","E","W"):
                horizontal=side in ("N","S")
                fixed=16 if side in ("N","E") else -16
                for lo,hi in (((-16,-4),(4,16)) if side in sides or side==yard_end else ((-16,16),)):
                    mid=(lo+hi)/2
                    box(x+(mid if horizontal else fixed),y+(fixed if horizontal else mid),floor,
                        hi-lo if horizontal else .35,.35 if horizontal else hi-lo,6)
                if side in sides:
                    for ofs in (-.72,.72):
                        a=(x+ofs,y) if horizontal else (x,y+ofs)
                        b=(a[0]+(0 if horizontal else fixed),a[1]+(fixed if horizontal else 0))
                        beam(a,b,0,floor,.095,.15,"dark_trim")
            # Four low platforms frame both trackways. Players can cross on foot.
            for dx in (-9,9):
                for dy in (-9,9):
                    box(x+dx,y+dy,floor,13.5,13.5,.36)
                    box(x+dx,y+dy*.27,floor+.36,13.5,.13,.02,"traffic")
            if depot:
                yard(x,y,yard_end)
            if stop["id"]=="central":
                cordon(x,y)
            if len(sides)==1 and not depot:
                end=next(iter(sides))
                u,v={"N":(0,-1),"S":(0,1),"E":(-1,0),"W":(1,0)}[end]
                for off in (-.72,.72):
                    beam((x+v*off,y+u*off),(x+u*10+v*off,y+v*10+u*off),0,floor,.095,.15,"dark_trim")
                box(x+u*10,y+v*10,floor,.55 if u else 2.8,2.8 if u else .55,.85,"traffic")
            # Lift cabin and call panel on the platform opposite the stairs.
            for side in (-1,1):
                box(x+9+side*1.28,y+10.2,floor+.36,.14,2.65,2.6,"petrol")
            box(x+9,y+11.48,floor+.36,2.7,.14,2.6,"petrol")
            box(x+9,y+10.2,floor+2.96,2.7,2.65,.16,"dark_trim")
            flights=stop["flights"]; rise=(stop["top"]-floor-.36)/flights
            base=floor+.36
            for i in range(flights):
                direction=1 if i%2==0 else -1
                lane=-11 if direction==1 else -8
                low=-12 if direction==1 else -5
                steps=math.ceil(rise/.17)
                for j in range(steps):
                    z=base+i*rise+j*rise/steps
                    box(x+low+direction*(j+.5)*7/steps,y+lane,z-.22,7/steps+.015,2.1,.22+rise/steps)
                box(x+(-4 if direction==1 else -13),y-9.5,base+(i+1)*rise-.26,2.1,5.2,.26)
            for dx in (-15,-2):
                box(x+dx,y-9.5,floor+6,.22,7,stop["top"]+2.8-floor-6)
            for dy in (-13,-6):
                box(x-8.5,y+dy,floor+6,13,.22,stop["top"]+2.8-floor-6)
            box(x-8.5,y-9.5,stop["top"]+2.8,13,7,.28)
            for i in range(0,flights,5):
                light(x-8,y-9.5,base+i*rise+2.5)
            light(x,y,floor+4.5,True)
            light(x+9,y+9,floor+3.8,True)
            sign(stop["label"].upper(),x-9,y+8,floor+2.5)
            sign("N–S  /  CROSSTOWN" if len(sides)==4 else "PLATFORM  /  STREET ACCESS",x-9,y+8,floor+1.9)
            detail("panel",x+11,y+13,floor+.36,1.8)
            detail("generator",x+12,y-12,floor+.36,2.5)
            detail("vent",x-13,y+13,floor+3,2)
        cls=unreal.load_class(None,"/Script/Survival.SurvivalMetroAccess")
        for port in ports:
            x,y,z=port["lower"]
            actor=spawn(cls,port["name"]+" · "+port["kind"],x,y,z+.925)
            access_actor(actor,port,False,to_world,palette["dark_trim"])
            if port["kind"]=="Ladder":
                for dx in (-.32,.32):
                    box(x+dx,y-.16,z,.06,.07,2.85,"dark_trim")
                for i in range(9):
                    box(x,y-.21,z+.25+i*.3,.7,.08,.055,"traffic")
        for (x,y),transforms in track_tiles.items():
            actor=spawn(facade,"Modular subway tracks",x,y,floor)
            actor.set_static_instances(props["track"],transforms)
        for ((x,y),finish),transforms in batches.items():
            actor=spawn(facade,"Metro "+finish,x,y,floor)
            actor.set_static_instances(cube,transforms)
            comp=actor.get_component_by_class(unreal.InstancedStaticMeshComponent)
            comp.set_collision_profile_name("BlockAll")
            comp.set_material(0,palette[finish])
        if not levels.save_current_level():
            raise RuntimeError("Could not save metro level")
    finally:
        if not levels.load_level(REGION):
            raise RuntimeError("Could not reopen the Crossroads region")
