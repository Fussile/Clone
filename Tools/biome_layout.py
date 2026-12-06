"""Regional ground cover and repeatable foliage placements in Crossroads map metres."""
from array import array
from collections import defaultdict
import math
import random
import struct
import sys
import zlib


def smooth(low, high, value):
    t = max(0., min(1., (value-low)/(high-low)))
    return t*t*(3.-2.*t)


class Surface:
    """Sample the same quantized surface that Unreal imports, including graded roads and pads."""
    def __init__(self, path, plan):
        self.width, self.depth = plan["size_m"]
        self.n = plan["terrain"]["resolution"]
        self.samples = array("H")
        self.samples.frombytes(path.read_bytes())
        if sys.byteorder != "little":
            self.samples.byteswap()
        if len(self.samples) != self.n**2:
            raise ValueError("Incomplete Crossroads terrain samples")

    def __call__(self, x, y):
        u = max(0.,min(self.n-1., x/self.width*(self.n-1)))
        v = max(0.,min(self.n-1., (1-y/self.depth)*(self.n-1)))
        i, j = min(int(u),self.n-2), min(int(v),self.n-2)
        k = j*self.n+i
        a,b = self.samples[k:k+2]
        c,d = self.samples[k+self.n:k+self.n+2]
        top = a+(b-a)*(u-i)
        return (top+(c+(d-c)*(u-i)-top)*(v-j)-32768)/128.


class Cover:
    def __init__(self, plan):
        self.cx,self.cy = plan["downtown_xy_m"]
        self.fields = [(s["plot_xy_m"],s["footprint_m"]) for s in plan["sites"]
                       if s["kind"]=="ranch" and "footprint_m" in s]

    def weights(self, x, y, z):
        urban = 1-smooth(.68,1.25,math.hypot((x-self.cx)/790,(y-self.cy)/610))
        grove = math.sin(x/163+1.2*math.sin(y/290)) + .76*math.cos(y/227-x/310)+.32*math.sin(y/61+x/92)
        forest = smooth(-.12,.99,grove)*(1-urban)
        # The same opening in the crowns admits meadow grass and changes the soil blend.
        opening = math.sin(x/46+math.sin(y/78))+.8*math.cos(y/55-x/69)
        forest *= 1-smooth(1.27,1.63,opening)
        for (fx,fy),(w,d) in self.fields:
            edge=max(abs(x-fx)-w*.5,abs(y-fy)-d*.5)
            if edge<85:
                forest *= smooth(8,85,edge)
        return forest,urban

    def write_mask(self, path, plan, height, clear, size=1024, habitat_path=None):
        rows=bytearray()
        grasses=bytearray()
        w,d=plan["size_m"]
        for j in range(size):
            y=d*(1-(j+.5)/size)
            rows.append(0)
            for i in range(size):
                x=w*(i+.5)/size
                forest,urban = self.weights(x,y,height(x,y))
                grade=math.hypot(height(x+5,y)-height(x-5,y),height(x,y+5)-height(x,y-5))/10
                density = (1-.75*urban)*(1-.80*forest)*(1-smooth(.32,.75,grade))
                open_ground = clear.allows(x,y)
                # This texture is sampled in ~5 m cells. A cell straddling pavement
                # still needs grass on its landscape side; each actual root is traced.
                if not open_ground and clear.planting:
                    open_ground = any(clear.allows(x+dx*w/size,y+dy*d/size)
                                      for dx,dy in ((-.49,-.49),(.49,-.49),(-.49,.49),(.49,.49)))
                field = density if open_ground else 0.
                understory = (.12+.85*forest)*(1-smooth(.32,.75,grade)) if open_ground else 0.
                flowers = field*(1-forest)*smooth(.12,.72,math.sin(x/14.7)*math.cos(y/21.6))
                grasses.extend(round(255*v) for v in (field,understory,flowers))
                # Keep PNG alpha nonzero. Importers may rewrite RGB in fully transparent texels.
                roof = any(test(x,y) for test in clear.roofs.get((int(x//64),int(y//64)),()))
                rows.extend((255 if roof else 0,round(forest*255),0))
                rows.append(32+round(223*smooth(.28,.82,grade)))
        def chunk(kind,data):
            return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data))
        def png(target, data, kind):
            header = struct.pack(">IIBBBBB",size,size,8,kind,0,0,0)
            target.write_bytes(bytes.fromhex("89504e470d0a1a0a")+chunk(b"IHDR",header)
                               +chunk(b"IDAT",zlib.compress(data))+chunk(b"IEND",b""))
        png(path,rows,6)
        if habitat_path:
            stride = 3*size
            png(habitat_path,b"".join(bytes(1)+grasses[i:i+stride] for i in range(0,len(grasses),stride)),2)
        return bytes(grasses)


class Clearances:
    """Index reserved land in 64 m cells, including routes that extend beyond their host parcel."""
    def __init__(self, plan, *, foundations=None, roofs=()):
        planting = foundations is not None
        self.planting=planting
        self.cells=defaultdict(list)
        def reserve(x0,y0,x1,y1,test):
            for i in range(math.floor(x0/64),math.floor(x1/64)+1):
                for j in range(math.floor(y0/64),math.floor(y1/64)+1):
                    self.cells[i,j].append(test)

        def pad(x,y,w,d,margin=8,yaw=0):
            a=math.radians(-yaw)
            c,s=math.cos(a),math.sin(a)
            hw,hd=w/2+margin,d/2+margin
            ex,ey=abs(c)*hw+abs(s)*hd,abs(s)*hw+abs(c)*hd
            reserve(x-ex,y-ey,x+ex,y+ey,lambda px,py: abs((px-x)*c+(py-y)*s)<=hw
                    and abs((py-y)*c-(px-x)*s)<=hd)

        def corridor(a,b,r):
            x,y=a[:2];xx,yy=b[:2];dx,dy=xx-x,yy-y
            length=max(.001,dx*dx+dy*dy)
            def inside(px,py):
                t=max(0,min(1,((px-x)*dx+(py-y)*dy)/length))
                return (px-x-t*dx)**2+(py-y-t*dy)**2<=r*r
            reserve(min(x,xx)-r,min(y,yy)-r,max(x,xx)+r,max(y,yy)+r,inside)

        for x,y,w,d,yaw in roofs:
            pad(x,y,w,d,margin=0,yaw=yaw)
        self.roofs = self.cells
        self.cells = defaultdict(list)
        for x,y,w,d,yaw in (foundations or ()):
            pad(x,y,w,d,margin=.35,yaw=yaw)
        for site in [*plan["sites"],*plan["communications"],*plan["substations"]]:
            if "footprint_m" in site and (not planting or site["id"]=="stadium"):
                pad(*site["plot_xy_m"],*site["footprint_m"],margin=.5 if planting else 12)
            approach=site.get("approach")
            if isinstance(approach,dict):
                for seg in approach.get("segments",[]):
                    corridor(seg["start"],seg["end"],approach["width_m"]/2+(.4 if planting else 8))
        for lot in plan["city_lots"]:
            pad(lot["x"],lot["y"],lot["w"],lot["d"],yaw=lot["yaw"],margin=.35 if planting else 8)
        for route in plan["m4_route"]:
            for seg in route["segments"]:
                corridor(seg["start"],seg["end"],route["width_m"]/2+(.6 if planting else 10))
        for river in plan["rivers"]:
            for a,b in zip(river["points_m"],river["points_m"][1:]):
                corridor(a,b,river["width_m"]/2+(2 if planting else 9))
        for lake in plan["lakes"]:
            x,y=lake["xy_m"];rx,ry=(r+(2 if planting else 10) for r in lake["radii_m"])
            reserve(x-rx,y-ry,x+rx,y+ry,lambda px,py,x=x,y=y,rx=rx,ry=ry:
                    ((px-x)/rx)**2+((py-y)/ry)**2<=1)
        for key,radius in (("fissure_m",50),("depot_fissure_m",39)):
            for a,b in zip(plan[key],plan[key][1:]):
                corridor(a,b,radius)
        for x,y,_,_,length,dx,_,_,_ in plan["quarantine"]["sections"]:
            pad(x,y,length if dx else 2,2 if dx else length,margin=1 if planting else 15)
        for hazard in plan["quarantine"]["hazards"]:
            pad(*hazard[:2],2,2,margin=6)
        grid=plan["grid"]
        for a,b in grid["spans"]:
            ends=[(grid["poles"][k]["x"],grid["poles"][k]["y"]) for k in (a,b)]
            if not planting:
                corridor(*ends,10)
            else:
                for x,y in ends:
                    pad(x,y,2,2,margin=1)
        airport=plan["facilities"]["airport"]
        from airfield_layout import RUNWAY_HALF, RUNWAY_Y
        pad(airport["x"],airport["y"]+RUNWAY_Y/2-14,2*RUNWAY_HALF+60,abs(RUNWAY_Y)+100)
        for stop in plan["metro"]["stops"].values():
            pad(*stop["xy"],14,12,margin=2)
        for hatch in plan["metro"]["hatches"]:
            pad(*hatch["xy"],2,2,margin=1)

    def allows(self,x,y):
        return not any(test(x,y) for test in self.cells.get((int(x//64),int(y//64)),()))


def stand_spacing(diameters, heights):
    # Target some crown overlap at full stocking. Use projected area so a mix of
    # broad alders and narrower conifers doesn't get the spacing of its smallest tree.
    scales = {n:max(.92,min(1.45,max(8.8/max(.1,d),15/max(.1,heights[n])))) for n,d in diameters.items()}
    rms = math.sqrt(sum((d*scales[n])**2 for n,d in diameters.items())/len(scales))
    return max(4.,min(9.,.82*rms)),scales


def scatter(plan,height,cover,clear,canopy,edge,saplings,spacing,tree_scales,understory=()):
    w,d=plan["size_m"]
    # Each candidate has a private seed so a blocked plot never shifts another district's planting.
    batches=defaultdict(list)
    for band,step in enumerate((spacing,11,10)):
        for i in range(math.ceil(w/step)):
            for j in range(math.ceil(d/step)):
                rng=random.Random((plan["seed"]<<32)+(band<<28)+(i<<14)+j)
                x,y=(i+.14+.72*rng.random())*step,(j+.14+.72*rng.random())*step
                if not (4<x<w-4 and 4<y<d-4) or not clear.allows(x,y):
                    continue
                z=height(x,y)
                forest,urban=cover.weights(x,y,z)
                grade=math.hypot(height(x+3,y)-height(x-3,y),height(x,y+3)-height(x,y-3))/6
                draw=rng.random()
                if band==0:
                    if grade>=.65 or draw>=.95*forest+.004*(1-urban):
                        continue
                    name=rng.choice(canopy if forest>.52 else edge)
                    size=tree_scales[name]*rng.uniform(.92,1.16)
                elif band==2:
                    if draw >= (.025+.22*smooth(.2,.9,grade))*(1-urban):
                        continue
                    name="Boulder" if rng.random()<.37 else "Stones"
                    size=rng.uniform(.52,1.44)
                else:
                    if grade>.75 or draw>(.20+.56*forest)*(1-.9*urban):
                        continue
                    name="Shrub" if rng.random()<.18 else "Fern" if forest>.45 else "Weeds"
                    if forest>.38 and name in ("Fern","Shrub") and rng.random()<.18:
                        name=rng.choice(saplings)
                        size=rng.uniform(.82,1.20) if name!="FirSapling" else rng.uniform(1.0,2.1)
                    elif understory and forest>.45:
                        name=rng.choice(understory)
                        size=rng.uniform(.85,1.3)
                        # Keep fern colonies visible beyond the near-field grass ring.
                        for _ in range(rng.randint(1,3)):
                            xx,yy=x+rng.uniform(-2.4,2.4),y+rng.uniform(-2.4,2.4)
                            if 0<xx<w and 0<yy<d and clear.allows(xx,yy):
                                batches[int(xx//256),int(yy//256),name].append(
                                    (xx,yy,height(xx,yy),rng.uniform(-180,180),rng.uniform(.76,1.18)))
                    else:
                        size=rng.uniform(.7,1.5)
                batches[int(x//256),int(y//256),name].append((x,y,z,rng.uniform(-180,180),size))
    return batches


def forage(plan, height, clear):
    """Keep one wood source and one mineral source per suitable patch of terrain."""
    w, d = plan["size_m"]
    spacing = 150
    for i in range(math.ceil(w/spacing)):
        for j in range(math.ceil(d/spacing)):
            for mineral in (False, True):
                seed = (plan["seed"] << 32) + (i << 16) + (j << 1) + int(mineral)
                rng = random.Random(seed)
                for attempt in range(24):
                    x = i*spacing + rng.uniform(5, min(spacing, w-i*spacing)-4)
                    y = j*spacing + rng.uniform(5, min(spacing, d-j*spacing)-4)
                    if not clear.allows(x,y):
                        continue
                    dz = math.hypot(height(x+2,y)-height(x-2,y), height(x,y+2)-height(x,y-2))
                    if dz > 1.15:
                        continue
                    z = height(x,y)
                    name = "Geode" if mineral else "Deadwood"
                    yield i, j, name, x, y, z, rng.uniform(-180,180), rng.uniform(.83,1.2)
                    break
