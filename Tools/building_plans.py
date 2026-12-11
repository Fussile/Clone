"""Furnished residential layouts in local metres. Negative Y faces the street."""
from dataclasses import dataclass, field
import math
import random


@dataclass
class House:
    parts: list = field(default_factory=list)
    doors: list = field(default_factory=list)
    fridge: tuple = ()
    safe: tuple = ()

    def put(self, mesh, x, y, bottom, width, depth, height, yaw=0, pitch=0):
        self.parts.append((mesh,(x,y,bottom+height/2),(width,depth,height),pitch,yaw))

    def wall(self, key, x, y, length, vertical=False, opening=None, window=False, outside=False):
        # The wall, leaf and jamb use the same centreline.
        height = 2.82
        def segment(a,b,bottom,h,mesh):
            if b<=a: return
            offset=(a+b)/2
            self.put(mesh,x+(0 if vertical else offset),y+(offset if vertical else 0),bottom,
                     .16 if vertical else b-a,b-a if vertical else .16,h)
        material="exterior" if outside else "partition"
        if opening is None:
            segment(-length/2,length/2,0,height,material)
            return
        half=1.10 if window else .64
        left,right=opening-half,opening+half
        assert -length/2 <= left and right <= length/2, key
        segment(-length/2,left,0,height,material)
        segment(right,length/2,0,height,material)
        segment(left,right,2.19,height-2.19,material)
        if window:
            segment(left,right,0,.84,material)
            segment(left,right,.84,1.35,"glass")
        else:
            self.doors.append((key,x+(0 if vertical else opening),y+(opening if vertical else 0),90 if vertical else 0))

    def bedroom(self,x,y):
        self.put("timber",x,y,0,1.46,2.03,.36)
        self.put("linen",x,y,.36,1.49,2.05,.18)
        self.put("linen",x,y+.65,.54,.99,.40,.13)
        self.put("Wardrobe",x+1.32,y-.08,0,.72,.54,1.85)


def residence(style,key):
    rng=random.Random(key)
    w,d = {"Villa":(16.,12.),"European":(12.4,10.6),"TimberStone":(14.,10.8)}[style]
    a,b=w/2,d/2
    h=House()
    entry = -a*.28 if style=="Villa" else 0.
    h.put("slab",0,0,-.14,w+.28,d+.28,.14)
    # Three street bays give the lounge and kitchen separate windows.
    for i,(lo,hi) in enumerate(((-a,entry-1.6),(entry-1.6,entry+1.6),(entry+1.6,a))):
        h.wall("entry" if i==1 else "front", (lo+hi)/2,-b,hi-lo,opening=0,window=i!=1,outside=True)
    h.wall("west",-a,0,d,True,0,True,True)
    h.wall("east",a,0,d,True,0,True,True)
    for i,(lo,hi) in enumerate(((-a,-1.35),(-1.35,1.35),(1.35,a))):
        h.wall("garden" if i==1 else "rear",(lo+hi)/2,b,hi-lo,opening=0,window=i!=1,outside=True)
    for side in (-1,1):
        pitch=22 if style=="TimberStone" else 13 if style=="Villa" else 29
        run=a+.35
        h.put("roof",side*a/2,0,2.82+a*.5*math.tan(math.radians(pitch)),run/math.cos(math.radians(pitch)),d+.7,.14,pitch=-side*pitch)
    for end in (-b,b):
        h.put("gable",0,end,2.82,w,.18,a*math.tan(math.radians(pitch)))
    h.put("timber",entry,-b-.7,0,3.4,1.4,.08)
    # A central passage leads from the public rooms to a separate garden exit.
    split={"Villa":-.65,"European":.75,"TimberStone":.12}[style]
    for side in (-1,1):
        lo,hi=sorted((side*1.1,side*a))
        cx=(lo+hi)/2
        h.wall("wing",cx,split,hi-lo)
        length=b-split
        bath=side==1 and style!="Villa"
        if bath:
            by=split+2.05
            h.wall("bath",1.1,(by+split)/2,2.05,True,0)
            h.wall("bath_back",cx,by,hi-lo)
            h.wall("bedroom_east",1.1,(b+by)/2,b-by,True,0)
            h.put("porcelain",a-1.08,split+1.12,0,1.60,.78,.46)
            h.put("porcelain",2.67,split+.53,0,.5,.64,.46)
            h.bedroom(cx,(b+by)/2)
        else:
            h.wall("bedroom_"+str(side),side*1.1,(split+b)/2,length,True,0)
            bedroom_center=(1.1+a-1.9)/2 if style=="Villa" and side==1 else cx
            h.bedroom(bedroom_center,b-1.35)
        if style=="Villa" and side==1:
            h.wall("ensuite",a-1.9,(b+split)/2,b-split,True,-1.1)
            h.put("porcelain",a-.9,b-1.2,0,.80,1.65,.5)
    if style=="European":
        h.wall("kitchen",1.1,(-b+split)/2,b+split,True,-.45)
    elif style=="Villa":
        h.put("timber",a-3.1,-b*.53,0,.95,2.1,.9)
        h.put("DiningChair",a-4.,-b*.54,0,.5,.52,.9,90)
    # The kitchen sink has a recessed bowl, rim and a raised tap.
    sink_y=split-.64
    h.put("timber",a-1.65,sink_y,0,.90,.76,.78)
    for dx in (-.35,.35):
        h.put("porcelain",a-1.65+dx,sink_y,.78,.13,.76,.12)
    for dy in (-.32,.32):
        h.put("porcelain",a-1.65,sink_y+dy,.78,.58,.12,.12)
    h.put("porcelain",a-1.65,sink_y,.78,.60,.53,.025)
    h.put("porcelain",a-1.31,sink_y,.9,.04,.04,.25)
    h.put("porcelain",a-1.39,sink_y,1.12,.19,.04,.04)
    # A working kitchen run along the east wall and a separate dining table.
    h.fridge=(a-.58,-b+1.02)
    cy=-b+2.2
    h.put("Range",a-.56,cy,0,.90,.74,.86,90)
    h.put("Hob",a-.56,cy,.86,.84,.69,.045,90)
    h.put("Dishwasher",a-.56,cy+.92,0,.76,.74,.86,90)
    h.put("timber",a-.56,cy+1.77,0,.86,.78,.9)
    h.put("CoffeeMaker",a-.56,cy+1.57,.9,.32,.31,.39)
    h.put("Toaster",a-.56,cy+1.97,.9,.29,.19,.19)
    tx,ty=2.45,-b+1.60
    h.put("DiningTable",tx,ty,0,1.55,.88,.77)
    for side in (-1,1): h.put("DiningChair",tx+.27*side,ty+side*.82,0,.48,.50,.89,0 if side==1 else 180)
    h.put("Loaf",tx-.30,ty,.77,.29,.13,.11)
    h.put("SodaBottle",tx+.38,ty,.77,.075,.075,.25)
    h.put("Mug",tx+.06,ty-.24,.77,.12,.09,.10)
    sx,sy=-a+1.10,-b+2.0
    h.put("linen",sx,sy,0,.86,2.35,.45)
    h.put("linen",sx-.36,sy,.45,.19,2.35,.42)
    h.put("DiningTable",sx+1.5,sy,0,.75,1.20,.43)
    h.safe=(-a+1.04,b-.64)
    # Mirror occasional plans, including the real entrances and furnishings.
    if rng.choice((False,True)):
        h.parts=[(m,(-x,y,z),size,-pitch,-heading) for m,(x,y,z),size,pitch,heading in h.parts]
        h.doors=[(k,-x,y,-angle) for k,x,y,angle in h.doors]
        h.fridge=(-h.fridge[0],h.fridge[1])
        h.safe=(-h.safe[0],h.safe[1])
        entry=-entry
    return h,entry,b
