"""Author Water plugin actors on Crossroads' existing heightfield."""
import hashlib
import math
import struct

import unreal

from watershed import watershed
from river_surface import river_material
from waterfall_art import place_falls


def place_water(plan, height, actors, existing, west, north, base_z, shore_material, boulder, scenic_rock):
    lakes, rivers = watershed(plan,height)
    w,d = plan["size_m"]
    def world(p):
        x,y,z = p
        return unreal.Vector(west+x*100,north+(d-y)*100,base_z+z*100)

    prefix = "CrossroadsHydrology_"
    previous = {str(t):a for a in existing for t in a.tags if str(t).startswith(prefix)}
    def managed(tag,cls,location,label):
        key = prefix+tag
        actor = previous.pop(key,None)
        if actor is None:
            actor = actors.spawn_actor_from_class(cls,location)
            if not actor:
                raise RuntimeError(f"Could not place {label}")
            actor.set_editor_property("tags", [unreal.Name(key)])
        else:
            actor.set_actor_location(location,False,False)
        actor.set_actor_label(label)
        return actor

    zone = managed("zone",unreal.WaterZone,world((w/2,d/2,0)),"Crossroads watershed")
    zone.set_editor_property("is_spatially_loaded",False)
    zone.set_editor_property("zone_extent",unreal.Vector2D((w+128)*100,(d+128)*100))
    # Keep narrow channels several water-info texels wide across the entire region.
    zone.set_editor_property("render_target_resolution",unreal.IntPoint(2048,2048))
    zone.water_mesh.set_editor_property("tile_size",1200.)
    # Coarse terrain LODs can bridge a narrow trench and cover its water. Bias only
    # components traversed by a channel, leaving their distance-based LOD transitions active.
    channel_points = [(west+x*100,north+(d-y)*100,r["half_width"]*100)
                      for r in rivers for x,y,_ in r["points"]]
    for terrain in existing:
        if isinstance(terrain,unreal.LandscapeProxy):
            for patch in terrain.get_components_by_class(unreal.LandscapeComponent):
                center,extent,_ = unreal.SystemLibrary.get_component_bounds(patch)
                if any(abs(x-center.x)<=extent.x+radius and abs(y-center.y)<=extent.y+radius
                       for x,y,radius in channel_points):
                    patch.modify()
                    patch.set_lod_bias(-1)
    # Create the zone before the bodies so their editor factory can find it.
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    channel_material = river_material(assets)
    bodies = {}
    for spec in lakes+rivers:
        lake = "center" in spec
        points = spec["points"]
        pos = (*spec["center"],spec["z"]) if lake else points[0]
        actor = managed(spec["id"],unreal.WaterBodyLake if lake else unreal.WaterBodyRiver,
                        world(pos),"Crossroads water - "+spec["id"])
        component = actor.get_water_body_component()
        component.set_editor_property("affects_landscape",False)
        component.set_water_zone_override(zone)
        # Scripted/commandlet placement can bypass the Water editor actor factory.
        if not component.get_water_material():
            kind = "Lake" if lake else "River"
            surface = unreal.load_asset("/Water/Materials/WaterSurface/Water_Material_"+kind)
            underwater = unreal.load_asset("/Water/Materials/PostProcessing/M_UnderWater_PostProcess_Volume")
            if surface:
                component.set_water_and_under_water_post_process_material(surface,underwater)
            lod = unreal.load_asset("/Water/Materials/WaterSurface/LODs/Water_Material_"+kind+"_LOD")
            if lod:
                component.set_water_static_mesh_material(lod)
            if not lake:
                transition = unreal.load_asset("/Water/Materials/WaterSurface/Transitions/Water_Material_River_To_Lake_Transition")
                if transition:
                    component.set_lake_transition_material(transition)
        channel = not lake and spec["id"]!="hydro-bend"
        # The river spline mesh expects full width. Keep the authored simulation at its baked scale.
        width_cm = spec.get("half_width",0)*(200 if channel else 100)
        depths = [300.]*len(points) if lake else [v*100 for v in spec["depths"]]
        if not unreal.CrossroadsWorldBake.configure_water_spline(actor,[world(p) for p in points],depths,
                                                                 width_cm):
            raise RuntimeError("Could not configure Water spline "+spec["id"])
        if channel:
            # Giving the body its stock spline mesh explicitly switches off the coarse
            # zone quadtree for this river. Its collision, flow and underwater PP stay native.
            segments=actor.get_components_by_class(unreal.SplineMeshComponent)
            stock=next((seg.static_mesh for seg in segments if seg.static_mesh),None)
            if not stock:
                raise RuntimeError("Water plugin river spline mesh unavailable for "+spec["id"])
            if component.get_water_material()!=channel_material:
                component.set_water_material(channel_material)
            if component.get_editor_property("water_mesh_override")!=stock:
                component.set_editor_property("water_mesh_override",stock)
            segments=actor.get_components_by_class(unreal.SplineMeshComponent)
            if len(segments)!=len(points)-1 or not all(seg.static_mesh for seg in segments):
                raise RuntimeError("Incomplete rendered river reaches on "+spec["id"])
        if not component.get_water_material():
            raise RuntimeError("Water plugin material missing for "+spec["id"])
        bodies[spec["id"]] = actor

    for spec in lakes:
        rows = spec["banks"]
        x,y = spec["center"]
        origin = world((x,y,spec["z"]))
        # Bake only raised or transitioning sectors. Buried patches of landscape do not need geometry.
        indices = []
        for i,row in enumerate(rows):
            j = (i+1)%len(rows)
            if not any(p[2]>height(*p[:2]) for r in (row,rows[j]) for p in r):
                continue
            for k in range(len(row)-1):
                a,b = i*len(row)+k,j*len(row)+k
                indices.extend((a,b+1,b,a,a+1,b+1))
        if not indices:
            continue
        verts = [world(p)-origin for row in rows for p in row]
        # Keep this asset stable on reruns and never replace an in-use mesh in place.
        fingerprint = hashlib.sha256(("bank3:"+shore_material.get_path_name()).encode())
        for v in verts:
            fingerprint.update(struct.pack("<fff",v.x,v.y,v.z))
        fingerprint.update(struct.pack(f"<{len(indices)}I",*indices))
        path = "/Game/Art/Crossroads/World/Biomes/Banks/SM_"+spec["id"]+"_"+fingerprint.hexdigest()[:12]
        mesh = assets.load_asset(path) if assets.does_asset_exist(path) else None
        if not mesh:
            mesh = unreal.CrossroadsWorldBake.create_road_mesh(path,verts,
                [unreal.Vector2D(v.x/200,v.y/200) for v in verts],indices,shore_material)
            if mesh and not assets.save_loaded_asset(mesh):
                raise RuntimeError("Could not save shoreline for "+spec["id"])
        if not mesh:
            raise RuntimeError("Could not build shoreline for "+spec["id"])
        bank = managed("bank_"+spec["id"],unreal.StaticMeshActor,origin,"Shoreline - "+spec["id"])
        comp = bank.static_mesh_component
        comp.set_static_mesh(mesh)
        comp.set_material(0,shore_material)
        comp.set_collision_profile_name("BlockAll")

    place_falls(plan,height,world,managed,assets,scenic_rock)
    reach = bodies["hydro-bend"]
    reach.set_editor_property("is_spatially_loaded",False)
    new_sim = prefix+"hydro_sim" not in previous
    bend = next(r for r in rivers if r["id"]=="hydro-bend")
    bounds = boulder.get_bounding_box()
    rocks = []
    for i, lateral, diameter in ((2,-.34,4.5),(3,.16,3.1),(5,.40,3.8)):
        a,b = bend["points"][i:i+2]
        dx,dy = b[0]-a[0], b[1]-a[1]
        offset = lateral*bend["half_width"]/math.hypot(dx,dy)
        x,y = a[0]-dy*offset,a[1]+dx*offset
        scale = diameter*100/max(1,bounds.max.x-bounds.min.x,bounds.max.y-bounds.min.y)
        # Leave part of each rock exposed to split the surface current.
        bed = height(x,y)-.25
        rise = max(scale,(a[2]+.35-bed)*100/max(1,bounds.max.z-bounds.min.z))
        z = bed-bounds.min.z*rise/100
        rock = managed(f"hydro_rock_{i}",unreal.StaticMeshActor,world((x,y,z)),f"Hydro bend - boulder {i}")
        rock.set_editor_property("is_spatially_loaded",False)
        rock.static_mesh_component.set_static_mesh(boulder)
        rock.static_mesh_component.set_collision_profile_name("BlockAll")
        rock.set_actor_scale3d(unreal.Vector(scale,scale,rise))
        rocks.append(rock)
    sim = managed("hydro_sim",unreal.ShallowWaterRiver,reach.get_actor_location(),"Hydro bend - baked river")
    sim.set_editor_property("is_spatially_loaded",False)
    sim_comp = sim.get_component_by_class(unreal.ShallowWaterRiverComponent)
    if not sim_comp:
        raise RuntimeError("Water Advanced river component unavailable")
    # Preserve the artist's baked textures and render state when rebuilding vegetation.
    for prop in ("source_river_water_bodies","sink_river_water_bodies"):
        if list(sim_comp.get_editor_property(prop)) != [reach]:
            sim_comp.set_editor_property(prop,[reach])
    contours = list(sim_comp.get_editor_property("bottom_contour_actors"))
    if new_sim or any(actor is None for actor in contours):
        # Saved PIE paths cannot resolve in the editor world. Rebind the generated boulders.
        sim_comp.set_editor_property("bottom_contour_actors", rocks)
    if new_sim:
        sim_comp.set_editor_property("bottom_contour_landscape_actors",[a for a in existing if isinstance(a,unreal.Landscape)])
        sim_comp.set_editor_property("resolution_max_axis",512)
        sim_comp.set_editor_property("render_state",unreal.ShallowWaterRenderState.WATER_COMPONENT)

    # Retire legacy query meshes only after every replacement has been configured.
    retired = list(previous.values()) + [a for a in existing if any(str(t).startswith("CrossroadsSurfaceWater_") for t in a.tags)]
    for actor in retired:
        if not actors.destroy_actor(actor):
            raise RuntimeError("Could not remove obsolete water actor")
    unreal.log(f"Crossroads: {len(lakes)} lakes and {len(rivers)} river reaches. Water Advanced reach: hydro-bend.")
    return lakes, rivers
