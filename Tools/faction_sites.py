"""Place small survivor settlements against the saved Crossroads terrain."""
import json
import math
import sys

# Profile ids are saved in the level. 0..5 are individual traders, 6..8 are gangs.
SITES = (
    (0, "farms", "Seed Exchange", False),
    (1, "car-lot", "Last Lift Garage", False),
    (2, "east-clinic", "Lantern Dispensary", False),
    (3, "dock-strip", "Ferry Stores", False),
    (4, "hill-town", "Hilltop Relay", False),
    (5, "lakehouse-southwest", "Needle and Hide", False),
    (6, "slaughterhouse", "Hide Yard", False),
    (7, "north-industry", "Scrap Union Yard", False),
    (8, "dry-town-east", "East Road Camp", False),
    (6, "north-lowlands", "Hide Yard foragers", True),
    (7, "north-apartments", "Scrap Union scavengers", True),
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
    ("Props/OfficeWorkstation/SM_OfficeWorkstation", 5, 1, 1.7, .8, 1.4),
    ("SM_SchoolDesk", 5, 1, 1.2, .75, .85),
)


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
        candidates = []
        for radius in range(30, 431, 10):
            for angle in range(0, 360, 15):
                a = math.radians(angle)
                x, y = ox+radius*math.cos(a), oy+radius*math.sin(a)
                if not (15 < x < plan["size_m"][0]-15 and 15 < y < plan["size_m"][1]-15):
                    continue
                if any(abs(x-ex) < w+75 and abs(y-ey) < d+75 for ex, ey, w, d in exclusions):
                    continue
                if any(math.hypot(x-px,y-py) < (220 if (profile<6) != (prior<6) else 85)
                       for prior, _, px, py, _ in placed):
                    continue
                if not all(clear.allows(x+dx,y+dy) for dx in (-10,-5,0,5,10) for dy in (-9,-4,0,4,9)):
                    continue
                levels = [height(x+dx,y+dy) for dx in (-9,0,9) for dy in (-8,0,8)]
                relief = max(levels)-min(levels)
                if relief <= 1.8:
                    candidates.append((radius + 45*relief, x, y))
            if candidates and radius > min(candidates)[0]:
                break
        if not candidates:
            raise ValueError(f"No clear settlement site near {key}")
        _, x, y = min(candidates)
        placed.append((profile, name, x, y, patrol))
    return placed


def place(tools):
    import unreal
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    saved = tools.parent/"Saved"/"WorldBake"
    plan = json.loads((saved/"world.json").read_text(encoding="utf-8"))
    sys.path.insert(0, str(tools))
    try:
        from biome_layout import Surface
        height = Surface(saved/"crossroads-height.r16", plan)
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
    known = {str(tag): a for a in existing for tag in a.tags if str(tag).startswith(prefix)}
    def actor(cls, key, label, pos):
        tag = prefix + key
        result = known.pop(tag, None)
        if not result:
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
    for profile, name, x, y, patrol in locations:
        key = f"{profile}_{int(patrol)}"
        marker = actor(outpost_class, key, name, point(x,y))
        marker.set_editor_property("profile", profile)
        marker.set_editor_property("patrol", patrol)
        if patrol:
            continue
        label = actor(unreal.TextRenderActor, key+"_sign", name+" sign", point(x,y-4.6)+unreal.Vector(0,0,222))
        lettering = label.get_component_by_class(unreal.TextRenderComponent)
        lettering.set_text(name.upper())
        lettering.set_world_size(26)
        lettering.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
        label.set_actor_rotation(unreal.Rotator(yaw=-90),False)
        props = [SHELTER, CRATE, DETAIL[profile]] if profile < 6 else [VAN, CRATE, SHELTER]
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
            obj.set_actor_scale3d(unreal.Vector(sx,sy,sz))
            obj.set_actor_location(base-unreal.Vector((bounds.max.x+bounds.min.x)*sx/2,
                                   (bounds.max.y+bounds.min.y)*sy/2,bounds.min.z*sz),False,False)
    for obsolete in known.values():
        actors.destroy_actor(obsolete)
    if not unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True):
        raise RuntimeError("Could not save Crossroads settlements")
