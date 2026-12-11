"""Place civic exteriors, usable entrances, and campus grounds."""
import math

HEROES = {
    "police": ("Bldg_Hero_CHA_A01", True),
    "civic": ("Bldg_Hero_Mid_NYG_Triangle_B01", True),
    "library": ("Bldg_Hero_SFB", False),
    "academic": ("Bldg_Hero_Low_SFD_Long", True),
    "hospital": ("Bldg_Hero_Mid_NYG_Triangle_B01", True),
    "tower": ("Bldg_Hero_NYG_Modern_Square_A01", True),
    "science": ("Bldg_Hero_NYG_Modern_Square_A01", True),
}
CAMPUS_SIZE = (178, 216)
CAMPUS_PARKING_END = -98


def hall(key, x, y, floor, width, depth, levels, yaw, role, title, box, door, cache, encounter,
         sign, art, palette, full_envelope=False, damaged_bay=False, interior=None):
    story = 4.0 if role in {"library", "civic"} else 3.65
    height = levels*story
    exterior_height = height + {"hospital": 5, "tower": 3}.get(role, 0)*story
    entry = 3.2 if role != "academic" else 2.6
    front = -depth/2
    skinned = art(key, "science" if role == "academic" and levels >= 3 else role, x, y, floor, width, depth, exterior_height, story, yaw, entry)
    cs, sn = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))

    def xy(u, v):
        return x+u*cs+v*sn, y-u*sn+v*cs

    def part(tag, label, u, v, dz, w, d, h, finish="classical_civic", **kwargs):
        pitch = kwargs.pop("pitch", 0)
        facing = kwargs.pop("facing", 0)
        box(f"{key}_{tag}", label, *xy(u,v), floor+dz, w, d, h, material=palette[finish],
            rotation=(pitch, yaw+facing), **kwargs)

    def leaf(tag, label, u, v, dz, w, h, *, reverse=False):
        door(f"{key}_{tag}", label, *xy(u,v), floor+dz, w, h, yaw=yaw, reverse=reverse, finish="petrol")

    part("foundation", "Building footing", 0, 0, -.98, width, depth, 1, "ShopTile", ground=True)
    # Native hero kits own their outline. A rectangular proxy would cut across their setbacks.
    if full_envelope or not skinned:
        for side in (-1, 1):
            part(f"side_{side}", "Exterior wall", side*(width/2-.15), 0, 0, .24, depth, height,
                 hidden=skinned)
            missing = 3. if damaged_bay and side>0 else 0.
            part(f"front_{side}", "Entrance wall", side*(width+entry)/4-missing/2, front+.15,
                 0, (width-entry)/2-missing, .24, height, hidden=skinned)
            if missing and height>story:
                part("upper_corner", "Upper facade", width/2-missing/2, front+.15, story,
                     missing,.24,height-story,hidden=skinned)
        if damaged_bay:
            for i,(lo,hi) in enumerate(((-width/2,-3.05),(-1.65,width/2))):
                part("rear_jamb_"+str(i),"Rear exit wall",(lo+hi)/2,depth/2-.15,0,hi-lo,.24,height)
        else:
            part("back", "Rear wall", 0, depth/2-.15, 0, width, .24, height, hidden=skinned)
        part("roof", "Roof", 0, 0, height, width, depth, .18, "dark_trim")
    part("header", "Entrance transom", 0, front+.12, 2.2, entry, .24, story-2.2, "glazing")
    for side in (-1,1):
        leaf(f"entry_{side}", title+" entrance", side*entry/4, front, 0, entry/2, 2.2, reverse=side>0)
    if interior:
        interior(key,x,y,floor,width,depth,levels,story,yaw,role,title)
    sign(key+"_sign", title.upper(), *xy(0,front-.24), floor+2.7, yaw=yaw+90)


def place_landmark(key, role, x, y, floor, box, door, cache, encounter, sign, art, palette, interior=None):
    width, depth, levels, title = {
        "police": (32, 24, 5, "Crossroads Police Headquarters"),
        "civic": (49, 32, 13, "Crossroads Civic Center"),
    }[role]
    box(key+"_plaza", "Public entrance plaza", x, y-depth/2-1.7, floor-.42,
        width*.53, 3.4, .42, material=palette["concrete"], ground=True)
    hall(key, x, y, floor, width, depth, levels, 0, role, title,
         box, door, cache, encounter, sign, art, palette, interior=interior)


def campus(key, x, y, floor, box, door, cache, encounter, sign, art, wreck, palette, interior=None):
    concrete = palette["concrete"]
    box(key+"_walk", "University central promenade", x, y-9, floor-1, 7, 155, 1,
        material=concrete, ground=True)
    box(key+"_plaza", "Library entrance plaza", x, y+60, floor-1, 40, 16, 1,
        material=concrete, ground=True)

    box(key+"_parking", "University parking lot", x, y-86, floor-1, 50, 24, 1,
        material=palette["asphalt"], ground=True)
    for side in (-1, 1):
        for i in range(8):
            px = x+side*(4.8+i*2.5)
            for row in (-1, 1):
                box(f"{key}_stall_{side}_{row}_{i}", "Parking stall line", px, y-86+row*7.7,
                    floor+.01, .095, 5.1, .017, material=palette["traffic"], collision=False)
            if i in (1, 5):
                wreck(f"{key}_car_{side}_{i}", px+side*1.24, y-78.5, floor, 90,
                      "BurnedSedan" if i==1 else "BurnedCompact")
    sign(key+"_campus_sign", "CROSSROADS UNIVERSITY", x-10, y-96.9, floor+2.45, size=46)

    wings = (
        (-51,-43, 43, 2, "Admissions"),
        ( 51,-43, 44, 3, "Humanities"),
        (-51, 16, 52, 3, "Science Hall"),
        ( 51, 16, 52, 4, "Engineering Hall"),
    )
    for i,(u,v,width,levels,title) in enumerate(wings):
        side = 1 if u>0 else -1
        depth = 34
        distance = abs(u)-depth/2-3.5
        box(f"{key}_branch_walk_{i}", "Academic hall approach", x+side*(3.5+distance/2), y+v,
            floor-1, distance+.18, 3.6, 1, material=concrete, ground=True)
        hall(f"{key}_wing_{i}", x+u, y+v, floor, width, depth, levels, side*90, "academic", title,
             box, door, cache, encounter, sign, art, palette, full_envelope=True, damaged_bay=True, interior=interior)
    hall(key+"_library", x, y+84, floor, 62, 42, 5, 0, "library", "University Library",
         box, door, cache, encounter, sign, art, palette, full_envelope=True, damaged_bay=True, interior=interior)
