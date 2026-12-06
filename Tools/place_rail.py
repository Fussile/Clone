"""Bake the underground level and paired, single-player metro access points."""
from collections import defaultdict
from pathlib import Path
import math
import os
import re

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
        ports.append(dict(id=hatch["id"],kind="Ladder",name="Service hatch",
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


def bake_level(project, metro, floor, ports, to_world, material_paths, crate_path):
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
        def light(x,y,z,bright=False):
            lamp=spawn(unreal.PointLight,"Metro emergency light",x,y,z)
            comp=lamp.get_component_by_class(unreal.PointLightComponent)
            comp.set_mobility(unreal.ComponentMobility.MOVABLE)
            comp.set_editor_property("cast_shadows",False)
            comp.set_editor_property("attenuation_radius",1650 if bright else 1000)
            comp.set_editor_property("intensity",2400 if bright else 850)
        def marker(tag,x,y):
            spawn(unreal.TargetPoint,"Metro encounter",x,y,floor+1.05,(tag,"EnemyEncounter","MetroEncounter"))
        def cache(tag,x,y):
            actor=spawn(unreal.load_class(None,"/Script/Survival.SurvivalSupplyCrate"),"Maintenance supplies",
                        x,y,floor+.45,(tag,))
            actor.set_editor_property("loot_name","Metro maintenance case")
            actor.set_editor_property("loot_profile",unreal.SurvivalLootProfile.BUILDING)
            actor.set_editor_property("spawn_chance_percent",65)
            actor.set_editor_property("timber_amount",0)
            actor.set_editor_property("stone_amount",0)
            comp=actor.get_component_by_class(unreal.StaticMeshComponent)
            mesh=unreal.load_asset(crate_path)
            comp.set_static_mesh(mesh)
            bounds=mesh.get_bounding_box()
            dims=bounds.max-bounds.min
            scale=unreal.Vector(85/dims.x,60/dims.y,65/dims.z)
            actor.set_actor_scale3d(scale)
            actor.set_actor_location(to_world(x,y,floor+.325)-(bounds.max+bounds.min)*.5*scale,False,False)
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
                for role,pattern in (("panel","panel|switchboard"),("vent","vent|duct"),("pipe","pipe.*straight|straight.*pipe"),("generator","generator")):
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
                if i%6==3:
                    light(a[0],a[1],floor+3.8)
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
            for side in ("N","S","E","W"):
                horizontal=side in ("N","S")
                fixed=16 if side in ("N","E") else -16
                for lo,hi in (((-16,-4),(4,16)) if side in sides else ((-16,16),)):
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
            if len(sides)==1:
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
            for i in range(0,flights,3):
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
