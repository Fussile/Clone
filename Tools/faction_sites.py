"""Place small survivor settlements against the saved Crossroads terrain."""
import json
import math
import sys

# Stable site ids are also the keys used when updating previously saved maps.
SITES = (
    (0, "farms", "Seed Exchange", False),
    (1, "car-lot", "Last Lift Garage", False),
    (2, "east-clinic", "Lantern Dispensary", False),
    (3, "dock-strip", "Ferry Stores", False),
    (4, "hill-town", "Hilltop Relay", False),
    (5, "lakehouse-southwest", "Needle and Hide", False),
    (6, "slaughterhouse", "Hide Yard", False),
    (7, "north-industry", "Breaker Yard", False),
    (8, "dry-town-east", "East Road Camp", False),
    (9, "lakehouse-west", "Old Pump Camp", False),
    (10, "south-ranch", "Drovers Camp", False),
    (11, "west-factory", "Kiln Yard", False),
    (12, "lakehouse-east", "Shore Freight Yard", False),
    (6, "north-lowlands", "Lowland foragers", True),
    (7, "north-apartments", "Apartment scavengers", True),
    (8, "hardware-east", "East Road lookouts", True),
)
HAZARDS = ("city-hospital", "city-police", "south-base", "south-depot",
           "power-southwest", "power-northeast", "air-reserve", "airport", "hangars")
# Reused world meshes, in metres, positioned away from NPC spawn slots.
WORLD = "/Game/Art/Crossroads/World/"
SHELTER = ("Landmarks/WeatheredBusStop/SM_WeatheredBusStop", 0, -6, 5.6, 2.5, 2.8)
VAN = ("SurveyDetail/AbandonedVan/SM_AbandonedVan", -7, 2, 5, 2.1, 2.4)
CRATE = ("Props/ScavengeCrate/SM_ScavengeCrate", 5, -3, 1.4, 1, 1)
DETAIL = (
    ("SM_WeatheredShelf", 5, 1, 2.0, .6, 1.8),
    ("Props/OfficeDrawer/SM_OfficeDrawer", 5, 1, .9, .7, 1.1),
    ("SM_HospitalBed", 5, 1, 2.1, 1, 1),
    ("Props/OfficeCooler/SM_OfficeCooler", 5, 1, .7, .7, 1.4),
    ("Props/OfficeDeskPC/SM_OfficeDeskPC", 5, 1, 1.7, .8, 1.4),
    ("SM_SchoolDesk", 5, 1, 1.2, .75, .85),
)


def camp_extent(profile):
    return (25, 20) if profile >= 11 else (14, 12)


def site_extent(profile, patrol):
    if profile < 6 or patrol:
        return 10, 9
    return camp_extent(profile)


def perimeter(w, d):
    """Return short panel runs with one traversable opening on the positive map-Y side."""
    for fixed, start, end, along_x in ((-d,-w,w,True), (d,-w,-2.5,True), (d,2.5,w,True),
                                       (-w,-d,d,False), (w,-d,d,False)):
        count = math.ceil((end-start)/4)
        length = (end-start)/count
        for i in range(count):
            at = start + (i+.5)*length
            yield (at,fixed,length,along_x) if along_x else (fixed,at,length,along_x)


def layouts(plan, height):
    from biome_layout import Clearances
    clear = Clearances(plan)
    by_id = {s["id"]: s for s in plan["sites"]}
    cx, cy = plan["downtown_xy_m"]
    exclusions = [(cx, cy, 880, 740)]
    for key in HAZARDS:
        site = by_id[key]
        w, d = site["footprint_m"]
        exclusions.append((*site["plot_xy_m"], w/2+120, d/2+120))
    placed = []
    for profile, key, name, patrol in SITES:
        site = by_id[key]
        ox, oy = site["plot_xy_m"]
        w, d = site_extent(profile, patrol)
        xs = [w*i/float(math.ceil(w/4)) for i in range(-math.ceil(w/4),math.ceil(w/4)+1)]
        ys = [d*i/float(math.ceil(d/4)) for i in range(-math.ceil(d/4),math.ceil(d/4)+1)]
        candidates = []
        for radius in range(30, 431, 10):
            for angle in range(0, 360, 15):
                a = math.radians(angle)
                x, y = ox+radius*math.cos(a), oy+radius*math.sin(a)
                if not (w+2 < x < plan["size_m"][0]-w-2 and d+2 < y < plan["size_m"][1]-d-2):
                    continue
                if any(abs(x-ex) < ew+76+w and abs(y-ey) < ed+76+d for ex, ey, ew, ed in exclusions):
                    continue
                if any(math.hypot(x-px,y-py) < (220 if (profile<6) != (prior<6) else 85)
                       for prior, _, px, py, _ in placed):
                    continue
                if not all(clear.allows(x+dx,y+dy) for dx in xs for dy in ys):
                    continue
                levels = [height(x+dx,y+dy) for dx in (-w,0,w) for dy in (-d,0,d)]
                relief = max(levels)-min(levels)
                if relief <= (4.2 if w >= 20 else 1.8):
                    candidates.append((radius + 45*relief, x, y))
            if candidates and radius > min(candidates)[0]:
                break
        if not candidates:
            raise ValueError(f"No clear settlement site near {key}")
        _, x, y = min(candidates)
        placed.append((profile, name, x, y, patrol))
    return placed


def place(tools, only_profile=None):
    import unreal
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    saved = tools.parent/"Saved"/"WorldBake"
    plan = json.loads((saved/"world.json").read_text(encoding="utf-8"))
    sys.path.insert(0, str(tools))
    try:
        from biome_layout import Surface
        height = Surface(saved/"regional-merged.r16", plan)
        locations = layouts(plan, height)
    finally:
        sys.path.remove(str(tools))
    existing = actors.get_all_level_actors()
    landscape = next(a for a in existing if isinstance(a, unreal.Landscape))
    origin = landscape.get_actor_location()

    def point(x, y):
        return unreal.Vector(origin.x+x*100, origin.y+(plan["size_m"][1]-y)*100, origin.z+height(x,y)*100)

    # All settlement pieces are always loaded so retries also find them in a partially streamed editor.
    prefix = "CrossroadsFaction_"
    known = {str(tag): a for a in existing for tag in a.tags if str(tag).startswith(prefix if only_profile is None else f"{prefix}{only_profile}_")}
    def actor(cls, key, label, pos):
        tag = prefix + key
        result = known.pop(tag, None)
        if result:
            result.modify()
        else:
            result = actors.spawn_actor_from_class(cls, pos)
            if not result:
                raise RuntimeError("Could not place " + label)
            result.set_editor_property("tags", [unreal.Name(tag)])
            result.set_editor_property("is_spatially_loaded", False)
        result.set_actor_label(label)
        result.set_actor_location(pos, False, False)
        return result

    outpost_class = unreal.load_class(None, "/Script/Survival.SurvivalOutpost")
    if not outpost_class:
        raise RuntimeError("Rebuild SurvivalEditor to place Crossroads settlements.")
    mine_class = unreal.load_class(None, "/Script/Survival.SurvivalQuarantineMine")
    def mesh_at(path):
        mesh = unreal.load_asset(WORLD+path)
        if not mesh:
            raise RuntimeError("Missing settlement mesh "+path)
        return mesh
    wall = mesh_at("Communications/CheckpointWall/SM_CheckpointWall")
    wire = mesh_at("Region/QuarantineWire/SM_QuarantineWire")
    hazard = mesh_at("RegionDetail/QuarantineMine/SM_QuarantineMine")
    def panel(mesh, pos, length, width, height_cm, along_x):
        bounds = mesh.get_bounding_box()
        size = bounds.max-bounds.min
        wide_x = size.x >= size.y
        sx,sy = (length/size.x,width/size.y) if wide_x else (width/size.x,length/size.y)
        scale = unreal.Vector(sx,sy,height_cm/size.z)
        rotation = unreal.Rotator(yaw=0 if wide_x == along_x else 90)
        pivot = unreal.Vector((bounds.min.x+bounds.max.x)*.5,(bounds.min.y+bounds.max.y)*.5,bounds.min.z)
        offset = unreal.MathLibrary.transform_location(unreal.Transform(unreal.Vector(),rotation,scale),pivot)
        return unreal.Transform(pos-offset,rotation,scale)

    for profile, name, x, y, patrol in locations:
        if only_profile is not None and profile != only_profile:
            continue
        key = f"{profile}_{int(patrol)}"
        marker = actor(outpost_class, key, name, point(x,y))
        marker.set_editor_property("profile", profile)
        marker.set_editor_property("patrol", patrol)
        if patrol:
            continue
        if profile >= 6:
            w,d = camp_extent(profile)
            base = point(x,y)
            walls, crests = [], []
            for dx,dy,length,along_x in perimeter(w,d):
                at = point(x+dx,y+dy)-base-unreal.Vector(0,0,18)
                walls.append(panel(wall,at,100*length+3,52,235,along_x))
                crests.append(panel(wire,at+unreal.Vector(0,0,230),100*length,48,46,along_x))
            marker.configure_perimeter(wall, wire, walls, crests)
            spots = [(-w+4,0),(w-4,-d+3)]
            if profile >= 11:
                spots.append((-w+4,-d+4))
            for i,(dx,dy) in enumerate(spots):
                mine = actor(mine_class,key+"_mine_"+str(i),name+" - marked hazard",point(x+dx,y+dy))
                comp = mine.get_component_by_class(unreal.StaticMeshComponent)
                comp.set_static_mesh(hazard)
                comp.set_relative_transform(panel(hazard,unreal.Vector(0,0,4),68,68,16,True), False, True)
        sign_y = camp_extent(profile)[1]-1.4 if profile >= 6 else -4.6
        sign_x = 6 if profile >= 6 else 0
        label = actor(unreal.TextRenderActor, key+"_sign", name+" sign", point(x+sign_x,y+sign_y)+unreal.Vector(0,0,222))
        lettering = label.get_component_by_class(unreal.TextRenderComponent)
        lettering.set_text(name.upper())
        lettering.set_world_size(26)
        lettering.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
        label.set_actor_rotation(unreal.Rotator(yaw=-90),False)
        props = [SHELTER, CRATE, DETAIL[profile]] if profile < 6 else [VAN, CRATE, SHELTER]
        if profile >= 6:
            # Put a staffed-looking booth at the open entrance; keep the passage and the roster pads clear.
            props[2] = (SHELTER[0],6,camp_extent(profile)[1]-3,*SHELTER[3:])
        if profile >= 11:
            props += [(SHELTER[0],-17,-14,*SHELTER[3:]),(CRATE[0],17,-13,*CRATE[3:])]
        if profile in (1, 3):
            props.append(VAN)
        if profile == 6:
            props.append(("SM_WeatheredShelf", -5, -5, 2, .65, 1.8))
        elif profile == 7:
            props.append(("Props/OfficeDrawer/SM_OfficeDrawer", 5, 2, 1, .7, 1.1))
        elif profile == 8:
            props.append(("Props/OfficeCooler/SM_OfficeCooler", 4, 2, .7, .7, 1.4))
        for index, (path, dx, dy, w, d, h) in enumerate(props):
            mesh = unreal.load_asset(WORLD + path)
            if not mesh:
                raise RuntimeError("Missing settlement mesh " + path)
            base = point(x+dx,y+dy)
            obj = actor(unreal.StaticMeshActor, key+"_"+str(index), name+" - "+path.split("/")[-1], base)
            comp = obj.static_mesh_component
            comp.set_static_mesh(mesh)
            comp.set_editor_property("ld_max_draw_distance", 28000)
            bounds = mesh.get_bounding_box()
            span = bounds.max-bounds.min
            sx, sy, sz = w*100/max(.01,span.x), d*100/max(.01,span.y), h*100/max(.01,span.z)
            if path.endswith("/SM_OfficeDeskPC"): sx=sy=sz=1.
            obj.set_actor_scale3d(unreal.Vector(sx,sy,sz))
            obj.set_actor_location(base-unreal.Vector((bounds.max.x+bounds.min.x)*sx/2,
                                   (bounds.max.y+bounds.min.y)*sy/2,bounds.min.z*sz),False,False)
    for obsolete in known.values():
        actors.destroy_actor(obsolete)
    if not unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True):
        raise RuntimeError("Could not save Crossroads settlements")
