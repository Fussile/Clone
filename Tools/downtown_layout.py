"""Bake the street grid, frontage lots, and abandoned traffic for Crossroads."""
from array import array
import math
import sys
import random


# Local streets meet the loop, and stop at the highway or the viaduct approaches.
STREETS = (
    ((2086, 2271), (2086, 2150), (2141, 2051)),
    ((2220, 2313), (2230, 2190), (2230, 2051)),
    ((2312, 2317), (2312, 2051)),
    ((2492, 2336), (2492, 2051)),
    ((2622, 2364), (2619, 2051)),
    ((2800, 2337), (2778, 2179), (2778, 2051)),
    ((2075, 2270), (2160, 2215), (2410, 2198), (2697, 2179), (2934, 2216)),
    ((1942, 2140), (2167, 2137), (2410, 2142)),
    ((2548, 2100), (2690, 2100), (2934, 2100)),
    ((2270, 1794), (2270, 2051)),
    ((2524, 1794), (2524, 2051)),
    ((2743, 1830), (2770, 2051)),
    ((2040, 1945), (2416, 1945), (2909, 1936)),
    ((1993, 1996), (2414, 1996), (2922, 1996)),
    ((2160, 2215), (2099, 2194), (2024, 2232)),
    ((2787, 2239), (2841, 2261), (2874, 2273)),
)


def streets():
    return [{"id": f"downtown-street-{index:02d}", "width_m": 8.5,
             "points_m": points} for index, points in enumerate(STREETS)]


def segment_samples(route, spacing):
    """Sample along the paved deck at distances independent of the bake tessellation."""
    remaining = spacing/2
    for segment in route["segments"]:
        a, b = segment["start"], segment["end"]
        length = math.dist(a[:2], b[:2])
        if length < .01:
            continue
        dx, dy = (b[0]-a[0])/length, (b[1]-a[1])/length
        while remaining < length:
            t = remaining/length
            pos = tuple(start+(end-start)*t for start, end in zip(a, b))
            if not segment["bridge"] and abs(b[2]-a[2])/length < .15:
                yield pos, dx, dy
            remaining += spacing
        remaining -= length


def lots_overlap(x, y, w, d, yaw, other):
    # Separating axes of the two oriented footprints, with a service passage.
    def axes(angle):
        theta = math.radians(-angle)
        return ((math.cos(theta), math.sin(theta)), (-math.sin(theta), math.cos(theta)))

    a, b = axes(yaw), axes(other["yaw"])
    dx, dy = other["x"]-x, other["y"]-y
    for ux, uy in (*a, *b):
        def span(basis, width, depth):
            return (width*abs(ux*basis[0][0]+uy*basis[0][1]) +
                    depth*abs(ux*basis[1][0]+uy*basis[1][1]))/2
        if abs(dx*ux+dy*uy) >= span(a, w, d)+span(b, other["w"], other["d"])+3:
            return False
    return True


def lot_is_available(available, x, y, dx, dy, width, depth):
    # Cover the rectangle with small discs. One diagonal-sized disc would reject
    # viable street frontage, especially between two parallel streets.
    nx, ny = math.ceil(width/9), math.ceil(depth/9)
    cell_w, cell_d = width/nx, depth/ny
    radius = math.hypot(cell_w, cell_d)/2
    for i in range(nx):
        u = (i+.5)*cell_w-width/2
        for j in range(ny):
            v = (j+.5)*cell_d-depth/2
            if not available(x+dx*u-dy*v, y+dy*u+dx*v, radius):
                return False
    return True


def bake_city(routes, height, available, seed):
    rng = random.Random(seed)
    buildings = []
    blockers = []
    city_routes = [route for route in routes if route["id"].startswith("downtown-street-")]
    outer_routes = [route for route in routes if route["id"] in {
        "slaughterhouse-road", "southwest-arterial", "northern-arterial", "southwest-clinic-access",
        "hospital-arterial", "southern-industrial-road", "east-clinic-road", "east-services-spur",
        "airport-road", "lakehouse-west-access", "winter-crossroad", "southwest-lake-access"}]
    for frontage, suffix, spacing, sizes in (
        (city_routes, "", 39, ((30, 27), (33, 31), (35, 36))),
        (city_routes, "_mid", 16, ((23, 20), (26, 22), (24, 19))),
        (outer_routes, "_outer", 18, ((40, 34), (43, 35), (45, 36))),
    ):
        for route in frontage:
            placements = list(segment_samples(route, spacing))
            last_frontage = None
            for index, ((x, y, z), dx, dy) in enumerate(placements):
                if suffix == "_outer":
                    distance = math.hypot(x-2451, y-2069)
                    target = 32 + 43*min(1, distance/2350)
                    if last_frontage and math.dist(last_frontage,(x,y)) < target:
                        continue
                    last_frontage = (x,y)
                # Reserve larger floor plates and leave a service alley between neighbors.
                for side in (-1, 1):
                    width, depth = rng.choice(sizes)
                    offset = route["width_m"]/2 + depth/2 + 3.2
                    px, py = x-dy*offset*side, y+dx*offset*side
                    if not lot_is_available(available, px, py, dx, dy, width, depth):
                        continue
                    yaw = math.degrees(math.atan2(-dy, dx)) + (180 if side == -1 else 0)
                    if any(lots_overlap(px, py, width, depth, yaw, lot) for lot in buildings):
                        continue
                    samples = [height(px+dx*u-dy*v, py+dy*u+dx*v)
                               for u in (-width/2, width/2) for v in (-depth/2, depth/2)]
                    if max(samples)-min(samples) > 2.8:
                        continue
                    ident = f'{route["id"]}_{index}_{side}{suffix}'
                    face = rng.choice(("StoneFacade", "OfficeFacade", "OfficeFacade", "CornerShop"))
                    core = math.hypot((px-2451)/340, (py-2069)/220) < 1
                    levels = 3 if face == "CornerShop" else rng.choice(
                        (13, 17, 21, 25) if core and face == "OfficeFacade" else (5, 9, 13))
                    if suffix == "_outer":
                        levels = rng.choice((2, 3, 4, 5, 6))
                    buildings.append(dict(id=ident, x=px, y=py, z=max(samples)+.08, road_z=z, setback=3.2,
                                          base=min(samples)-.35, w=width, d=depth,
                                          yaw=yaw,
                                          facade=face, levels=levels))
    for route in city_routes:
        # Barricade local roads at intervals with a staggered pedestrian gap.
        for index, ((x, y, z), dx, dy) in enumerate(segment_samples(route, 81)):
            blockers.append(dict(id=f'{route["id"]}_{index}', x=x, y=y, z=z, dx=dx, dy=dy,
                                 yaw=math.degrees(math.atan2(-dy, dx)), width=route["width_m"]))
    return buildings, blockers


def bake_traffic(routes, sites, blockers, seed):
    rng = random.Random(seed+9101)
    towns = [s["plot_xy_m"] for s in sites if "plot_xy_m" in s and
             s["kind"] in {"village", "shops", "highrise", "garage", "services", "suburbs"}]
    parked = []
    for route in routes:
        ident = route["id"]
        if route["width_m"] < 7 or ident.endswith("_access"):
            continue
        highway = "highway" in ident
        city = ident.startswith("downtown-")
        for index, ((x, y, z), dx, dy) in enumerate(segment_samples(route, 26 if city else 39 if highway else 56)):
            near_town = any(math.hypot(x-tx, y-ty) < 205 for tx, ty in towns)
            if rng.random() > (.92 if city else .90 if highway else .80 if near_town else .16):
                continue
            if any(math.hypot(x-b["x"], y-b["y"]) < 8 for b in blockers):
                continue
            offset = (route["width_m"]/2-1.48) * rng.choice((-1, 1))
            px, py = x-dy*offset, y+dx*offset
            if any(math.hypot(px-car["x"], py-car["y"]) < 6.8 for car in parked):
                continue
            yaw = math.degrees(math.atan2(-dy, dx)) + rng.choice((0, 180)) + rng.uniform(-12, 12)
            model = rng.choices(("BurnedSedan", "BurnedCompact", "RustedTruck", "AbandonedVan"),
                                (30, 28, 12 if highway else 4, 36))[0]
            parked.append(dict(id=f"{ident}_{index}", x=px, y=py, z=z-.015, yaw=yaw, model=model))
    return parked


def align_city_foundations(lots, heightmap, size):
    """Give floor plates and their rear landings clearance above the imported R16 terrain."""
    pixels = array("H")
    pixels.frombytes(heightmap.read_bytes())
    if sys.byteorder != "little":
        pixels.byteswap()
    n = math.isqrt(len(pixels))
    if n < 2 or n*n != len(pixels):
        raise ValueError(f"Invalid square landscape heightmap: {heightmap}")
    step_x, step_y = (span/(n-1) for span in size)
    result = []
    for lot in lots:
        if lot["id"].endswith("_outer"):
            result.append(lot)
            continue
        # Include grid vertices next to the footprint so interpolation at its
        # perimeter, including the fire landing, stays below the finished floor.
        c, s = math.cos(math.radians(lot["yaw"])), math.sin(math.radians(lot["yaw"]))
        x, y = lot["x"], lot["y"]
        w, d = lot["w"]/2, lot["d"]/2
        reach = math.hypot(w,d+3.)+max(step_x,step_y)*2
        high = lot["z"]
        for j in range(max(0,int((size[1]-y-reach)/step_y)), min(n,math.ceil((size[1]-y+reach)/step_y)+1)):
            dy = size[1]-j*step_y-y
            for i in range(max(0,int((x-reach)/step_x)), min(n,math.ceil((x+reach)/step_x)+1)):
                dx = i*step_x-x
                u, v = c*dx-s*dy, s*dx+c*dy
                if abs(u)<=w+step_x and -d-step_y<=v<=d+3.+step_y:
                    high = max(high,(pixels[j*n+i]-32768)/128.+.08)
        result.append(dict(lot,z=high))
    return result


def tower_interior(width, depth, levels, style, grade_drop=0.):
    """Local mesh placements in metres. The rear stair core has a landing at each end."""
    core = 6.4
    well = 2.14
    rear = depth/2-core/2
    height = levels*3.65
    parts = []
    def part(mesh, x, y, center_z, w, d, h, pitch=0, yaw=0):
        parts.append((mesh, (x,y,center_z), (w,d,h), pitch,yaw))
    # Continue the bottom fire landing down to grade on sloping lots.
    # The last tread extends just below the lowest foundation survey point.
    if grade_drop > .05:
        steps = math.ceil(grade_drop/.17)
        rise = grade_drop/steps
        for step in range(steps):
            x = -3.05-(step+.5)*.30
            top = -(step+1)*rise
            part("slab",x,depth/2+1.56,top-.055,.305,1.4,.11)
            if step%3 == 0 or step==steps-1:
                part("wall",x,depth/2+2.24,top+.45,.045,.045,.90)
        run_length = steps*.30
        part("wall",-3.05-run_length/2,depth/2+2.24,.90-grade_drop/2,
             math.hypot(run_length,grade_drop),.05,.05,math.degrees(math.atan2(grade_drop,run_length)))
    for side in (-1,1):
        part("wall",side*(width/2-.14),0,(height+3.65)/2,.28,depth,height-3.65)
    part("wall",0,-depth/2+.14,(height+3.65)/2,width,.28,height-3.65)
    for n in range(levels):
        z = n*3.65
        # The escape's full-storey landings sit at x=-2.35. Keep a genuine opening
        # in the structure AND the visual facade at each occupied level.
        for left,right in ((-width/2,-3.05),(-1.65,width/2)):
            part("wall",(left+right)/2,depth/2-.14,z+1.825,right-left,.28,3.65)
        part("wall",-2.35,depth/2-.14,z+3,1.4,.28,1.30)
        suite_end=depth*.04
        suite_depth=depth/2+suite_end
        apartment=style=="CornerShop" or (style=="StoneFacade" and n%3!=1)
        finish="hardwood" if n and (apartment or n%3==1) else "ceramic"
        part(finish,0,-depth/2+suite_depth/2,z+.008,width-.42,suite_depth-.05,.016)
        part("ceramic",0,(suite_end+depth/2-core)/2,z+.008,width-.42,depth/2-core-suite_end,.016)
        # A short threshold bridges the facade reveal to the outboard escape landing.
        part("stainless",-2.35,depth/2+.065,z-.04,1.42,.17,.08)
        if n:
            part("slab",0,-core/2,z-.12,width,depth-core,.24)
            part("slab",0,depth/2-.77,z-.12,width,1.54,.24)
            centre=rear-.77
            def strip(x0,x1,y0,y1):
                part("slab",(x0+x1)/2,(y0+y1)/2,z-.12,x1-x0,y1-y0,.24)
            strip(-width/2,-well,depth/2-core,depth/2-1.54)
            east=width/2-(2.84 if levels>=5 else 0.)
            strip(well,east,depth/2-core,depth/2-1.54)
            strip(-well,well,depth/2-core,centre-well)
            strip(-well,well,centre+well,depth/2-1.54)
            if levels>=5:
                strip(east,width/2,depth/2-core,depth/2-core+.40)
                strip(east,width/2,depth/2-core+3.12,depth/2-1.54)
            # Guards around the well leave the rear landing open to the corridor.
            for yoff in (-well,well):
                for lo,hi in ((-well,-.62),(.62,well)) if yoff>0 else ((-well,well),):
                    part("stainless",(lo+hi)/2,centre+yoff,z+1.,hi-lo,.045,.055)
                    part("stainless",lo,centre+yoff,z+.5,.045,.045,1.)
                    part("stainless",hi,centre+yoff,z+.5,.045,.045,1.)
            for side in (-1,1):
                part("stainless",side*well,centre,z+1.,.045,2*well,.055)
            # A cross corridor serves both suites without passing through desks or beds.
            for side in (-1,1):
                cx=side*width/4
                for edge in (-1,1):
                    span=width/4-.89
                    part("plaster",cx+edge*(span/2+.89),depth*.04,z+1.55,span,.16,3.10)
            part("plaster",0,-depth*.23,z+1.55,.16,depth*.54,3.10)
            for side in (-1,1):
                x=side*width*.29
                part("hardwood",side*(width/2-.23),-depth*.23,z+.12,.13,depth*.50,.24)
                # An entry console and a place to put down bags sit inside each suite.
                part("hardwood",side*width*.10,-depth*.07,z+.41,1.35,.43,.82)
                part("Mug",side*width*.10,-depth*.07,z+.88,.10,.10,.12)
                if style=="CornerShop" or (style=="StoneFacade" and n%3!=1):
                    part("linen",x,-depth*.29,z+.37,1.52,2.1,.60)
                    part("linen",side*width*.22,-depth*.07,z+.24,1.75,.7,.48)
                    part("linen",side*width*.22,-depth*.07-.29,z+.64,1.75,.15,.37)
                    part("Wardrobe",side*width*.39,-depth*.16,z+.9,1.15,.6,1.8)
                    part("DiningTable",side*width*.17,-depth*.21,z+.38,1.45,.82,.76)
                    part("DiningChair",side*width*.17,-depth*.21+.80,z+.45,.48,.48,.90)
                    part("Range",side*width*.40,-depth*.37,z+.44,.8,.7,.88)
                    part("stainless",side*width*.40,-depth*.37+.98,z+.46,.74,1.14,.92)
                    part("Refrigerator",side*width*.40,-depth*.37+2.02,z+.91,.78,.74,1.82)
                    part("Mug",side*width*.17,-depth*.21,z+.82,.1,.1,.12)
                elif n%3==1:
                    part("files",side*width*.39,-depth*.11,z+.73,1.8,.55,1.46)
                    part("stainless",side*width*.38,-depth*.36,z+.46,1.8,.65,.92)
                    part("CoffeeMaker",side*width*.38,-depth*.36,z+1.12,.32,.34,.4)
                    part("DiningTable",x,-depth*.24,z+.40,2.9,1.25,.80)
                    for end in (-1,1):
                        part("DiningChair",x+end*.78,-depth*.24+.95,z+.46,.52,.52,.92)
                        part("DiningChair",x+end*.78,-depth*.24-.95,z+.46,.52,.52,.92,0,180)
                else:
                    for dy in (-depth*.28,-depth*.12):
                        part("desk",x,dy,z+.62,1.56,.79,1.24)
                        part("DiningChair",x,dy+.91,z+.45,.52,.52,.90)
                    part("files",side*width*.40,-depth*.15,z+.83,1.5,.65,1.66)
                    part("CoffeeMaker",side*width*.17,-depth*.35,z+1.08,.33,.33,.4)
                    part("timber",side*width*.17,-depth*.35,z+.44,.9,.65,.88)
        # The square well is open through all levels. A 30-degree level landing
        # meets the rear corridor, and the other 330 degrees hold 22 risers.
        centre=rear-.77
        inner,outer=.59,2.10
        half=math.radians(7.5)
        radial=(inner*math.cos(half)+outer)/2
        tread_size=(outer-inner*math.cos(half),2*outer*math.sin(half),.10)
        def tread(angle,top):
            a=math.radians(angle)
            part("HelicalTread",radial*math.cos(a),centre+radial*math.sin(a),top-.05,
                 *tread_size,yaw=-angle)
        for angle in (82.5,97.5): tread(angle,z)
        part("stainless",0,centre+2.14,z-.05,1.09,.60,.10)
        if n+1<levels:
            for i in range(22):
                angle=105+(i+.5)*15
                a=math.radians(angle)
                top=z+(i+1)*3.65/22
                tread(angle,top)
                for radius in (.65,2.04):
                    x,y=radius*math.cos(a),centre+radius*math.sin(a)
                    if i%2==0 or i==21:
                        part("stainless",x,y,top+.47,.044,.044,.94)
                    chord=2*radius*math.sin(half)
                    part("stainless",x,y,top+.94,math.hypot(chord,3.65/22),.045,.05,
                         math.degrees(math.atan2(3.65/22,chord)),-angle-90)
    return parts


def stamp_city(lots, blockers, box, facade, prop, door, cache, furnishing, tower, church, ladder, palette, home, access, authored=None):
    church_lot = min((lot for lot in lots if min(lot["w"],lot["d"]) >= 27),
                     key=lambda lot: math.hypot(lot["x"]-2451,lot["y"]-2069),default=None)
    for lot in lots:
        key = "CrossroadsInfill_"+lot["id"]
        x, y, z, w, d, yaw = (lot[k] for k in ("x", "y", "z", "w", "d", "yaw"))
        angle = math.radians(yaw)
        c, s = math.cos(angle), math.sin(angle)

        def point(u, v):
            return x+c*u+s*v, y-s*u+c*v

        def slab(suffix, label, u, v, floor, width, depth, height, finish, pitch=0, heading=yaw):
            box(key+suffix, label, *point(u,v), floor, width, depth, height,
                material=palette[finish], rotation=(pitch, heading))

        slab("_base", "City block foundation", 0, 0, lot["base"], w, d, z-lot["base"], "concrete")
        rise = z-lot["road_z"]
        if rise > .50 and not lot["id"].endswith("_outer"):
            # Steep streets get a side approach along the frontage. Keep the bottom
            # tread at street height and a level landing directly outside the lobby.
            steps = math.ceil(rise/.17)
            tread = .30
            high_end = 1.18
            low_end = high_end+steps*tread
            west = -w/2-.20
            east = w/2+.20
            slab("_entry_landing","Lobby landing",(west+high_end)/2,-d/2-1.15,
                 z-.18,high_end-west,2.3,.18,"concrete")
            for step in range(steps):
                top = z-(step+1)*rise/steps
                slab(f"_approach_step_{step}","Lobby approach step",high_end+(step+.5)*tread,-d/2-1.15,
                     top-.18,tread+.005,2.3,.18,"concrete")
            slab("_lower_walk","Lower sidewalk",(low_end+east)/2,-d/2-1.15,
                 lot["road_z"]-.18,east-low_end,2.3,.18,"concrete")
        elif rise > .17:
            run = lot["setback"]
            pitch = math.atan2(rise,run)
            slab("_entry_ramp", "Lobby approach", 0, -d/2-run/2,
                 z-rise/2-.15, math.hypot(run,rise), 2.3, .15, "concrete",
                 math.degrees(pitch), yaw-90)
            walkway_width = (w+.4-2.3)/2
            for side in (-1, 1):
                slab(f"_walk_{side}", "Entry sidewalk", side*(walkway_width+2.3)/2, -d/2-1.15,
                     z-.20, walkway_width, 2.3, .20, "concrete")
        else:
            slab("_walk", "Street sidewalk", 0, -d/2-1.15, z-.20, w+.4, 2.3, .20, "concrete")
        if lot["id"].endswith("_outer"):
            hx,hy = point(0,0)
            home(key+"_house",hx,hy,z,yaw)
            continue
        if lot is church_lot:
            church(key+"_parish",x,y,z,yaw,w,d)
            continue
        style = lot["facade"]
        if style == "CornerShop":
            style = "StoneFacade"

        height = lot["levels"]*3.65
        wall = "classical_civic" if style == "StoneFacade" else "modern"
        shell_only = bool(authored and authored(key+"_panels",style,w,d,height,3.65,1.75))
        # A few damaged corners alternate with intact street frontages.
        breach = shell_only and sum(map(ord,lot["id"])) % 4 == 0
        # Make the street-level recessed foyer reachable through a real door.
        for side in (-1, 1):
            slab(f"_foyer_{side}", "Foyer side wall", side*(w/2-.13), 0,
                 z, .26, d, 3.65, wall)
            gap = 3. if breach and side==1 else 0.
            u = side*(w+1.75)/4-gap/2
            slab(f"_front_{side}", "Retail display backing", u, -d/2+.22,
                 z, (w-1.75)/2-gap, .42, 3.65, wall)
        door(key+"_foyer_door", "Lobby door", *point(0,-d/2), z, 1.75, 2.35, yaw=yaw)
        slab("_lintel", "Lobby door lintel", 0, -d/2+.22, z+2.35, 1.75, .42, 1.30, wall)
        if shell_only:
            slab("_rear_wall","Service wall",0,d/2-.14,z,w,.28,3.65,wall)
            # Leave a weather-tight shell and the street entrance for authored interiors.
            slab("_roof_cap", "Roof", 0, 0, z+height, w, d, .22, "dark_trim")
            facade(key+"_panels", style, x,y,z,w,d,height,yaw,3.65,1.75,breach=breach)
            continue
        tower(key, x, y, z, yaw, wall, tower_interior(w, d, lot["levels"], lot["facade"], z-lot["base"]))

        # Fit the ground-floor program ahead of the rear stair landings.
        access(key+"_escape","escape",*point(0,d/2+1.56),z,yaw,lot["levels"])
        for n in range(lot["levels"]):
            door(key+f"_escape_exit_{n}","Fire exit",*point(-2.35,d/2-.14),z+n*3.65,1.37,2.25,yaw=yaw,finish="petrol")
        if lot["levels"]>=5:
            access(key+"_lift","lift",*point(w/2-1.42,d/2-6.4+.40+1.36),z,yaw,lot["levels"])
        d -= 6.4
        x, y = point(0, -3.2)

        def furnish(suffix, label, mesh, u, v, size, facing=0):
            furnishing(key+"_"+suffix, label, mesh, *point(u, v), z, size, yaw+facing)

        def partition(suffix, v, left, right, opening):
            # Two jambs leave a 1.8 m opening onto the next room.
            for side, (start, end) in enumerate(((left, opening-.9), (opening+.9, right))):
                slab(f"_{suffix}_{side}", "Interior partition", (start+end)/2, v, z,
                     end-start, .18, 3.24, wall)

        if lot["facade"] == "CornerShop":
            partition("stockroom", d*.18, -w/2, w/2, w*.23)
            for side in (-1, 1):
                furnish(f"aisle_{side}", "Market shelving", "shelf", side*w*.23, -d*.12,
                        (d*.30, .86, 1.75), 90)
            furnish("till", "Checkout desk", "desk", -w*.29, -d*.37, (2.2,.85,1.05))
            furnish("delivery", "Stockroom shelving", "shelf", -w*.24, d*.34, (w*.33,1,2))
            furnish("packing", "Receiving bench", "desk", w*.33, d*.36, (2.1,.9,1.1))
            furnish("display_table","Food display","DiningTable",w*.31,-d*.20,(1.5,.8,.76))
            for index,mesh in enumerate(("Preserves","Loaf","SodaBottle")):
                furnishing(key+"_goods_"+mesh,mesh,mesh,*point(w*.31+(index-1)*.40,-d*.20),z+.76,
                           ((.13,.13,.17),(.32,.15,.13),(.085,.085,.25))[index],yaw)
            reward, profile = "Stockroom provisions", "FOOD"
        elif style == "StoneFacade":
            partition("waiting", -d*.05, -w/2, w/2, 0)
            for side in (-1, 1):
                # Both exam suites open onto the central passage from the waiting room.
                for section, (start, end) in enumerate(((-d*.05, d*.14), (d*.14+1.8, d/2))):
                    slab(f"_exam_{side}_{section}", "Exam room wall", side*1.6,
                         (start+end)/2, z, .18, end-start, 3.24, wall)
                furnish(f"bed_{side}", "Examination bed", "bed", side*w*.30, d*.25,
                        (2.15,1.0,.85), 90)
            furnish("reception", "Clinic reception", "desk", -w*.28, -d*.25, (2.5,.9,1))
            # Keep the reception queue and the exam entrances clear.
            for i in range(2):
                slab(f"_waiting_seat_{i}", "Waiting bench", w*.29, -d*(.20+i*.13),
                     z, 2.3,.62,.45,"timber")
            furnish("exam_files", "Medical records", "files", w*.35, d*.40, (1.6,.65,1.4))
            for side in (-1,1):
                slab(f"_prep_{side}","Exam preparation counter",side*w*.40,d*.20,z,.76,2.0,.9,"stainless")
                furnish(f"stool_{side}","Exam room chair","DiningChair",side*w*.22,d*.25,(.52,.52,.9))
            reward, profile = "Clinic supply case", "MEDICAL"
        else:
            partition("records", d*.14, -w/2, w/2, -w*.21)
            slab("_archive_divider", "Archive partition", w*.08, d*.37, z, .18,
                 d*.26, 3.24, wall)
            for side in (-1, 1):
                furnish(f"office_{side}", "Public service desk", "desk", side*w*.24,
                        -d*.15, (2.8,1.1,1.35), 180)
            furnish("files", "Record cabinets", "files", w*.27, d*.34, (2.2,.72,1.85))
            furnish("sorting", "Records sorting desk", "desk", -w*.20, d*.32, (2.4,1,1.1))
            furnish("public_files", "Intake filing cabinet", "files", -w*.39, -d*.32, (1.5,.65,1.45))
            for side in (-1,1):
                furnish(f"desk_chair_{side}","Office desk chair","DiningChair",side*w*.24,-d*.15-.92,(.52,.52,.9))
                furnish(f"waiting_chair_{side}","Public waiting chair","DiningChair",side*w*.13,-d*.32,(.54,.53,.9),180)
            reward, profile = "Archive supply case", "OFFICE"
        original_center = point(0, 3.2)
        loot_position = point(-w*.36, d*.43)
        x, y = original_center
        d += 6.4
        # A hatch over the rear landing connects the last occupied floor to the roof.
        hatch_u, hatch_v = -w/2+2.4, d/2-2.4
        left,right = -w/2-.18,w/2+.18
        front,back = -d/2-.18,d/2+.18
        for tag,u0,u1,v0,v1 in (
            ("front",left,right,front,hatch_v-1),("back",left,right,hatch_v+1,back),
            ("west",left,hatch_u-1,hatch_v-1,hatch_v+1),
            ("east",hatch_u+1,right,hatch_v-1,hatch_v+1)):
            slab("_roof_"+tag,"Roof slab",(u0+u1)/2,(v0+v1)/2,z+height,
                 u1-u0,v1-v0,.34,"dark_trim")
        last_floor = z+(lot["levels"]-1)*3.65
        ladder(key+"_ladder",*point(hatch_u,hatch_v),last_floor,z+height+.34,yaw)
        facade(key+"_panels", style, x, y, z, w, d, height, yaw, 3.65, 1.75, escape=True)
        cache(key+"_lobby_cache", reward, *loot_position, z,
              profile=profile, chance=82)

    for barrier in blockers:
        key = "CrossroadsStreetBarrier_"+barrier["id"]
        x,y,z,dx,dy,yaw,w = (barrier[field] for field in ("x","y","z","dx","dy","yaw","width"))
        for side in (-1, 1):
            offset = w/2-1.42
            px, py = x-dy*offset*side, y+dx*offset*side
            prop(f"{key}_concrete_{side}", "Downtown concrete barricade", "CheckpointWall",
                 px+dx*side*2.7, py+dy*side*2.7, z, (2.8,.68,1.25), yaw=yaw+90, health=170)
            prop(f"{key}_wire_{side}", "Downtown wire barricade", "TimberWire",
                 px-dx*side*2.7, py-dy*side*2.7, z, (2.7,1.05,1.05), yaw=yaw+83, health=95)
