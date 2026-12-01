"""Walkable site layouts for Crossroads' regional plots."""
import math
from dataclasses import dataclass


@dataclass
class Site:
    box: object
    door: object
    ramp: object
    cache: object
    encounter: object
    sign: object
    window: object
    bed: object
    furniture: object
    shell: object
    pair: object
    scatter: object
    palette: dict
    key: str
    name: str
    x: float
    y: float
    z: float
    width: float
    depth: float
    wall: str

    def part(self, key, label, dx, dy, z, w, d, h, finish, **options):
        self.box(f"{self.key}_{key}", label, self.x+dx, self.y+dy, self.z+z,
                 w, d, h, material=self.palette[finish], **options)

    def leaf(self, key, label, dx, dy, z, width, height=2.25, **options):
        self.door(f"{self.key}_{key}", label, self.x+dx, self.y+dy, self.z+z, width, height, **options)

    def partition(self, key, y, span, opening, width, height, z=0, label="Interior door",
                  finish="timber"):
        start, end = span
        left, right = opening-width/2, opening+width/2
        for i, (a, b) in enumerate(((start, left), (right, end))):
            if b>a:
                self.part(f"{key}_{i}", "Interior partition", (a+b)/2, y, z, b-a, .22, height, self.wall)
        self.part(key+"_header", "Door lintel", opening, y, z+2.25, width, .22,
                  height-2.25, self.wall)
        self.leaf(key+"_leaf", label, opening, y, z, width, finish=finish)

    def building(self, suffix, width, depth, height, entry, *, dx=0, dy=0, finish="timber"):
        x, y = self.x+dx, self.y+dy
        front = self.shell(self.box, self.key+suffix, x, y, self.z, width, depth, height,
                           entry, self.palette[self.wall], self.palette["dark_trim"],
                           clear_height=3.1 if entry>3.3 else 2.35)
        door_key = self.key+suffix+"_entry"
        if entry>3.3:
            self.door(door_key, "Loading shutter", x, front-.09, self.z,
                      entry, 3.1, roll_up=True, finish="petrol")
        elif entry>=2:
            self.pair(self.door, door_key, "Entrance doors", x, front-.04, self.z, entry, 2.35, finish)
        else:
            self.door(door_key, "Entrance door", x, front-.04, self.z, entry, 2.35, finish=finish)
        return front

    def label(self, front):
        self.part("fascia", "Signboard", 0, front-self.y-.16, 2.61,
                  min(self.width*.78, 15), .26, .58, "dark_trim")
        self.sign(self.key+"_label", self.name.upper(), self.x, front-.31, self.z+3.04, size=34)

    def storage(self, key, label, dx, dy, z=0, **loot):
        self.cache(f"{self.key}_{key}", label, self.x+dx, self.y+dy, self.z+z, **loot)

    def walker(self, key, dx, dy, z=0, runner=False):
        self.encounter(f"{self.key}_{key}", f"{self.name} encounter",
                       self.x+dx, self.y+dy, self.z+z, runner=runner)


def homes(site, ranch=False):
    w, d = site.width*.82, site.depth*.84
    if ranch:
        w = site.width*.58
    h = 3.0
    front = site.building("_house", w, d, h, 1.35, finish="timber") - site.y
    porch_w = min(5.4, w*.52)
    site.part("porch_cover", "Porch roof", 0, front-.93, 2.58, porch_w, 2.12, .18, "dark_trim")
    for side in (-1, 1):
        site.part(f"porch_post_{side}", "Porch post", side*(porch_w/2-.14), front-1.78,
                  0, .14, .14, 2.58, "timber")
        site.part(f"eave_{side}", "Eave fascia", side*(w/2+.09), 0, h-.07,
                  .17, d+.72, .23, "timber")
    chimney_x = -w*.39
    roofline = h+(w/2-abs(chimney_x))*math.tan(math.radians(17))
    site.part("chimney", "Brick chimney", chimney_x, -d*.24, h, .72, 1.0,
              roofline-h+.93, "StationBrick")
    site.part("chimney_cap", "Chimney cap", chimney_x, -d*.24, roofline+.93,
              .86, 1.14, .13, "concrete")
    # Paired pitched surfaces preserve a recognizable roofline on cabins and farmhouses.
    for side in (-1, 1):
        site.part(f"roof_pitch_{side}", "Pitched roof", side*w/4, 0, h+w*.25*math.tan(math.radians(17)),
                  (w*.5+.35)/math.cos(math.radians(17)), d+.75, .19, "dark_trim", rotation=(-side*17, 0))
    for side in (-1, 1):
        offset = side*w*.25
        span = (0, w/2-.18) if side>0 else (-w/2+.18, 0)
        site.partition(f"bedrooms_{side}", d*.04, span, offset, 1.3, 2.95)
        site.part(f"dresser_{side}", "Bedroom dresser", offset, d*.39, 0, 1.6, .54, .92, "timber")
        site.part(f"bed_{side}", "Mattress", offset+side*.9, d*.28, .39, .95, 1.9, .17, "linen")
        site.part(f"bed_base_{side}", "Bed frame", offset+side*.9, d*.28, 0, .95, 1.9, .39, "timber")
        site.part(f"bed_lamp_{side}", "Nightstand", offset-side*.85, d*.38,
                  0, .47, .47, .54, "timber")
    site.part("bedroom_divider", "Bedroom divider", 0, d*.27, 0, .22, d*.44, 2.95, site.wall)
    site.part("hearth", "Fireplace", -w*.39, -d*.24, 0, .8, 1.24, 1.27, "concrete")
    site.part("table", "Kitchen table", w*.27, -d*.22, 0, 1.4, .8, .78, "timber")
    site.storage("pantry", "Household provisions", -w*.27, d*.23, food_amount=1, water_amount=2)
    if ranch:
        dx = site.width*.415
        site.building("_tool_shed", 3.15, 4.3, 2.75, 1.4, dx=dx, dy=site.depth*.24)
        site.storage("tools", "Farm tools and timber", dx, site.depth*.24+.93, timber_amount=10)
        shed_x, shed_y = -site.width*.408, site.depth*.235
        site.building("_produce_shed", 4.3, 5.8, 2.85, 1.6, dx=shed_x, dy=shed_y)
        site.scatter(site.key+"_produce_shed", site.x+shed_x, site.y+shed_y, site.z,
                     ((-1.4,-.8), (1.4,-.3), (1.35,1.5), (-1.4,1.75)),
                     (79, 10, 2, 1, 1, 7), 92)
        for row in range(3):
            site.part(f"field_{row}", "Fallow planting bed", site.width*.414, -site.depth*.26+row*.74,
                      0, 2.4, .43, .15, "soil", collision=False)
    else:
        site.walker("resident", w*.28, d*.23)


def retail(site, use_windows):
    w, d = site.width*.92, site.depth*.90
    front = site.building("_market", w, d, 3.65, 2.6, finish="petrol")
    site.label(front)
    for side in (-1, 1):
        site.part(f"display_awning_{side}", "Shop awning", side*w*.29, front-site.y-.73, 2.96,
                  w*.36, 1.5, .15, "petrol",collision=False)
        site.part(f"shop_plinth_{side}", "Brick stall riser", side*w*.29, front-site.y-.12, 0,
                  w*.36, .28, .48, "StationBrick")
    if use_windows:
        for side in (-1, 1):
            site.window(f"{site.key}_display_{side}", site.x+side*w*.24, front, site.z)
    for i in range(4):
        dx = (i-1.5)*w*.15
        site.part(f"shelf_{i}_base", "Retail gondola base", dx, -d*.05, 0, .63, d*.39, .25, "dark_trim")
        for tier in range(3):
            site.part(f"shelf_{i}_{tier}", "Retail shelving", dx, -d*.05, .45+tier*.43,
                      .64, d*.39, .065, "petrol")
        site.part(f"shelf_{i}_back", "Shelf back", dx, -d*.05, .25, .11, d*.39, 1.15, "dark_trim")
    site.part("checkout", "Checkout counter", w*.33, -d*.31, 0, 2.1, .75, 1.0, "timber")
    site.partition("stockroom", d*.24, (-w/2+.12,w/2-.12), 0, 1.55, 3.5,
                   label="Stockroom door", finish="petrol")
    for i in range(2):
        site.furniture(f"{site.key}_stock_shelf_{i}", "Weathered stockroom shelf", "shelf",
                       site.x-w*.27+i*1.12, site.y+d*.42, site.z)
    site.storage("inventory", "Stockroom supplies", w*.25, d*.36, food_amount=3, water_amount=3)
    site.walker("shop_walker", -w*.33, d*.13)


def civic(site, medical=False, classroom=False):
    w, d = site.width*.88, site.depth*.84
    front = site.building("_main", w, d, 4.25, 3.0, finish="petrol")
    site.label(front)
    for side in (-1, 1):
        site.window(f"{site.key}_wing_window_{side}", site.x+side*w*.335, front, site.z)
        site.part(f"wing_sill_{side}", "Stone window sill", side*w*.335, front-site.y-.19,
                  .48, min(3.6,w*.27), .36, .15, "concrete")
    site.part("porch", "Entry canopy", 0, front-site.y-.84, 3.42, w*.49, 1.95, .27, "classical_civic")


def industrial(site, kind):
    w, d = site.width*.90, site.depth*.86
    hall_height = 8.4
    front = site.building("_works", w, d, hall_height, 4.5 if kind!="terminal" else 3.2, finish="petrol")
    for i in range(6):
        bay = (i-2.5)*w/6
        for side in (-1, 1):
            site.part(f"clerestory_{side}_{i}", "Factory clerestory", bay, side*(d/2+.03),
                      5.7, w/6-.55, .10, 1.6, "glazing", collision=False)
    # The loading opening stays unobstructed on the approach.
    if kind=="terminal":
        site.label(front-.14)
    else:
        site.sign(site.key+"_loading_sign", site.name.upper(), site.x+2.5, front-.27, site.z+4.45, size=42)
    for side in (-1, 1):
        for index in range(3):
            dy = -d*.26+index*d*.16
            site.part(f"rack_{side}_{index}", "Industrial storage", side*w*.37, dy,
                      0, 1.58, 1.08, 1.4, "petrol")
            site.part(f"load_{side}_{index}", "Crated cargo", side*w*.37, dy,
                      1.42, 1.37, .84, .66, "timber")
        site.part(f"apron_line_{side}", "Loading lane stripe", side*2.9, front-site.y-2.5,
                  .014, .12, 4.65, .023, "traffic", collision=False)
    site.partition("service_room", d*.19, (-w/2+.12,w/2-.12), 0, 1.55, 5.24,
                   label="Service room door", finish="petrol")
    if kind=="power":
        for i in range(3):
            dx = (i-1)*w*.24
            site.part(f"equipment_{i}", "Generator bank", dx, d*.35, 0, 2.25, 2, 1.65, "dark_trim")
            site.part(f"stack_{i}", "Exhaust stack", dx, d*.34, hall_height+.20, .86, .86, 4+i*.6, "concrete")
    elif kind=="terminal":
        site.part("counter", "Check-in counter", -w*.22, -d*.13, 0, 8.6, .82, 1.12, "petrol")
        site.part("observation", "Terminal observation room", w*.29, d*.19, 5.60,
                  5.4, 4.0, 2.7, "modern")
    else:
        site.part("bench", "Maintenance workbench", -w*.24, d*.33, 0, 3.65, .89, .96, "timber")
    site.storage("recovery", "Maintenance locker", w*.27, d*.34, timber_amount=9, stone_amount=4)
    site.walker("yard_walker", -w*.23, .3, runner=kind=="power")


def offices(site, count):
    w, d, storey = site.width*.83, site.depth*.86, 3.45
    front = site.building("_tower", w, d, count*storey, 3.0, finish="petrol")
    site.label(front)
    for i in range(count):
        for side in (-1, 1):
            site.part(f"glass_band_{i}_{side}", "Window band", side*w*.27, -d/2-.035,
                      i*storey+1.03, w*.26, .08, 1.36, "glazing", collision=False)


def place_site(box, door, ramp, cache, encounter, sign, window, bed, furniture, shell, pair,
               key, descriptor, x, y, z, w, d, palette, scatter):
    site = Site(box, door, ramp, cache, encounter, sign, window, bed, furniture, shell, pair, scatter, palette,
                key, descriptor["name"], x, y, z, w, d, descriptor["architecture"])
    kind, ident = descriptor["kind"], descriptor["id"]
    if kind in {"village", "suburbs", "ranch"}:
        homes(site, ranch=kind=="ranch")
    elif kind=="shops":
        retail(site, use_windows=ident not in {"car-lot","dock-strip"})
    elif kind in {"clinic","hospital","civic"}:
        civic(site, medical=kind in {"clinic","hospital"}, classroom=ident in {"school","university"})
    elif kind in {"industry","airport"}:
        industrial(site, "terminal" if kind=="airport" else "power" if ident.startswith("power-") else "works")
    elif kind=="highrise":
        if ident == "city-towers":
            site.x -= 4.4  # Keep the east annex entrance and sidewalk clear.
        offices(site, 22 if ident=="city-towers" else 9)
    else:
        raise ValueError(f"No interior layout for {ident} ({kind})")
