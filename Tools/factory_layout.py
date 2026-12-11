"""Layouts in metres around each works' existing survey point. The staff yard is south."""
from dataclasses import dataclass, field
import random

YARD = (144., 100.)
HALL = (116., 52.)


@dataclass
class Works:
    parts: list = field(default_factory=list)
    doors: list = field(default_factory=list)
    vehicles: list = field(default_factory=list)
    lockers: list = field(default_factory=list)
    signs: list = field(default_factory=list)

    def put(self, mesh, x, y, bottom, length, width, height, yaw=0, pitch=0):
        self.parts.append((mesh, (x,y,bottom+height/2), (length,width,height), pitch, yaw))

    def opening_wall(self, axis, fixed, lo, hi, height, exits, material):
        def span(a,b,z,h):
            if b <= a: return
            cx,cy = ((a+b)/2,fixed) if axis=="x" else (fixed,(a+b)/2)
            self.put(material,cx,cy,z,b-a,.28,h,0 if axis=="x" else 90)
        cursor = lo
        for tag,at,width,head in exits:
            span(cursor,at-width/2,0,height)
            span(at-width/2,at+width/2,head,height-head)
            x,y = (at,fixed) if axis=="x" else (fixed,at)
            self.doors.append((tag,x,y,width,head,0 if axis=="x" else 90))
            cursor=at+width/2
        span(cursor,hi,0,height)


def works_plan(west):
    p=Works()
    rng=random.Random("west press works" if west else "east pump works")
    # Through freight: receiving at the west end, shipping at the east.
    p.put("yard",0,0,-.85,*YARD,.83)
    p.put("floor",0,14,-.12,*HALL,.12)
    for col in range(12):
        for row in range(5):
            p.put("SM_TileFloorFactory_01",-58+(col+.5)*116/12,-12+(row+.5)*52/5,.001,116/12,52/5,.018)
    for side,tag in ((-1,"receiving"),(1,"dispatch")):
        p.opening_wall("y",side*58,-12,40,9.2,[(tag,8,6.4,5.1)],"brick")
        p.put("SM_LoadingDock_01",side*61,16,0,5.4,3.,1.05,90)
        p.put("SM_LightTruck_01",side*64,18,0,6.2,2.3,2.5,90)
    p.opening_wall("x",-12,-58,58,3.2,[("clock_in",-22,2.,2.35),("staff_exit",30,1.6,2.35)],"brick")
    p.opening_wall("x",40,-58,58,3.2,[("north_exit",0,1.6,2.35)],"brick")
    for y in (-12,40):
        for bay in range(12):
            x=-58+(bay+.5)*116/12
            p.put("SM_FactoryWindows_01",x,y,3.2,116/12,.18,3.25)
            p.put("steel",x-116/24+.12,y,3.2,.24,.38,3.25)
        p.put("brick",0,y,6.45,116,.28,2.75)
    # Four longitudinal roof strips alternate with daylight monitors.
    for a,b in ((-12,-1),(1,13),(15,27),(29,40)):
        p.put("steel",0,(a+b)/2,9.2,116.5,b-a,.15)
    for y in (0,14,28):
        p.put("glass",0,y,9.35,116.5,2.05,.09)
    for x in range(-56,58,14):
        p.put("SM_SteelBeam_01",x,14,8.72,52,.38,.48,90)
        for y in (-11.5,25,39.5):
            p.put("steel",x+2.4 if x==0 and y==39.5 else x,y,0,.42,.42,8.8)
        for y in (2,19):
            p.put("SM_FluorescentLight_01",x,y,7.9,2.2,.28,.28)
    # Main forklift aisle and transverse aisle to the personnel entrance.
    for y in (5.6,10.4):
        p.put("paint",0,y,.026,115,.12,.012)
    for x in (-23.5,-20.5):
        p.put("paint",x,-3,.026,.1,17,.012)
    # A transparent production sequence, with tooling and work in progress at each cell.
    stages = (("SM_Industrial_HydraulicPress_01","SM_MetalLathe_Machinery_01",
               "SM_MetalLathe_Machinery_01","SM_Industrial_HydraulicPress_01")
              if west else ("SM_MetalLathe_Machinery_01","SM_Industrial_PumpMotorSkid_01",
                             "SM_Industrial_PumpMotorSkid_01","SM_DieselGenerator_01"))
    for lane,y in enumerate((-3,17)):
        for stage,machine in enumerate(stages):
            x=(-36,-13,8,29)[stage]
            for i in range(2):
                cx=x+i*5.8
                p.put(machine,cx,y,0,4.3,2.15,3.5 if "Press" in machine else 2.1,90 if lane else -90)
                p.put("steel",cx+1.7,y-2.5,0,1.65,.9,.9)
                p.put("SM_Plastic_Crate02",cx+1.7,y-2.5,.9,.72,.45,.3)
            p.put("SM_WoodenCableDrum_01" if not west else "SM_WoodCrate_02",x-3,y+2.1,0,1.3,1.,1.)
    if west:
        # Bridge crane above the press line; the hook hangs over the die-change bay.
        for y in (-8.6,2.7): p.put("steel",-11,y,6.8,88,.36,.55)
        for x in (-18,-16.2): p.put("SM_SteelBeam_01",x,-3,7.28,12.8,.5,.52,90)
        p.put("steel",-17,-5,6.65,2.7,1.6,.85)
        for dx in (-.33,.33): p.put("steel",-17+dx,-5,4.65,.06,.06,2.)
        p.put("steel",-17,-5,4.52,1.45,.2,.22)
    else:
        # The assembly line feeds a pressure-test header and a pair of service tanks.
        for x in (37,42):
            p.put("SM_WaterTank",x,20.6,0,3.5,3.5,4.25)
        p.put("SM_SteelPipe_01",18.5,22.4,2.8,34,.26,.26)
        for x in (6,17,29): p.put("steel",x,22.4,0,.18,.24,2.85)
    # Inspection gallery with steps up from the shipping end of the floor.
    p.put("steel",30.5,33.5,3.30,55,13,.24)
    for a,b in ((3,52.8),(55.2,58)):
        p.put("steel",(a+b)/2,27.13,4.50,b-a,.065,.075)
        for i in range(max(1,int((b-a)/2.4))+1):
            count=max(1,int((b-a)/2.4))
            p.put("steel",a+(b-a)*i/count,27.13,3.54,.065,.065,.99)
    for i in range(22):
        top=(i+1)*3.54/22
        p.put("steel",54,27-(21.5-i)*.30,top-.08,2.22,.305,.08)
        if i%3==0:
            for x in (52.94,55.06): p.put("steel",x,27-(21.5-i)*.30,top,.06,.06,.96)
    for x in (52.94,55.06):
        p.put("steel",x,23.7,2.72,7.49,.065,.065,-90,28.2)
    p.put("desk",16,34,3.54,2.8,1.,1.10)
    p.put("DiningChair",16,32.8,3.54,.52,.5,.9)
    p.put("SM_ElectricalPanel_01",33,38.5,3.54,3.4,.48,1.8)
    # Raw material storage faces receiving; finished stock faces dispatch.
    for x in (-51,48):
        for y in (-4,18):
            p.put("SM_Wearhouse_Shelf_01",x,y,0,8.,1.8,3.4,90)
            for i in range(3):
                p.put("SM_WoodCrate_01",x,y-2.3+2.3*i,.18,1.25,.95,.93)
        p.put("SM_Forklift_Diesel_01",x,13,0,3.3,1.48,2.2,15 if x<0 else 165)
    # Rear workshops open individually onto the cross aisle. Each partition encloses a room.
    for idx,(a,b,label) in enumerate(((-58,-27,"Tool crib"),(-27,-4,"Maintenance"),
                                        (4,28,"Inspection"),(28,58,"Plant services"))):
        cx=(a+b)/2
        p.opening_wall("x",27,a,b,3.25,[(f"room_{idx}",cx,1.65,2.3)],"partition")
        p.put("partition",b,33.5,0,13,.19,3.25,90)
        if idx==0:
            for x in (a+4,b-4): p.put("SM_Wearhouse_Shelf_02",x,33,0,5.8,1.2,2.7,90)
        elif idx==1:
            p.put("SM_MetalLathe_Machinery_01",cx-3,35,0,3.4,1.5,1.85)
            p.put("SM_ElectricalPanel_01",b-2,38.6,0,1.4,.5,1.85)
        elif idx==2:
            for dx in (-5,4):
                p.put("desk",cx+dx,35,0,2.2,.9,1.05)
                p.put("DiningChair",cx+dx,33.9,0,.55,.55,.92)
        else:
            for dx in (-6,4): p.put("SM_DieselGenerator_01",cx+dx,34,0,4.7,2.,2.6)
            p.put("SM_ElectricalPanel_01",cx,38.4,0,2.8,.58,2.1)
        p.lockers.append((f"store_{idx}",label+" supplies",a+2.6,29.4,"OFFICE" if idx==2 else "BUILDING"))
        p.signs.append((f"label_{idx}",label.upper(),cx,26.8,2.57))
    # Staff lot with two rows and a drive aisle. Wrecks never occupy the entrance path.
    for row,y in enumerate((-44,-29)):
        for i in range(17):
            x=-66+i*3.1
            p.put("paint",x,y,.008,.11,5.5,.018)
            if i<16 and (i+row)%3!=1 and abs(x+22)>3.:
                p.vehicles.append((f"staff_{row}_{i}",x+1.55,y,rng.uniform(-6,6)+(90 if row else -90),
                                   rng.choice(("BurnedSedan","BurnedCompact","AbandonedVan"))))
    # Shipping yard: a forklift can pass between the container rows and reach the east door.
    for row,y in enumerate((-43,-31)):
        for i in range(4):
            x=14+13.2*i
            name=f"SM_ShippingContainer_0{1+(row+i)%3}"
            p.put(name,x,y,0,12.0,2.44,2.59)
            if (i+row)%3==0: p.put("SM_ShippingContainer_02",x,y,2.59,12.,2.44,2.59)
    p.put("SM_Forklift_Diesel_02",34,-21,0,3.3,1.5,2.2,23)
    for i in range(9):
        x=7+(i%5)*3.1; y=-20-(i//5)*2.7
        p.put("SM_WoodCrate_01",x,y,0,1.6,1.25,1.12,i*9)
    for i in range(30):
        x=rng.choice((-1,1))*rng.uniform(35,67)
        y=rng.choice((-47.5,-19.,43.8))+rng.uniform(-.8,.8)
        p.put("SM_DebrisCardBoard_01" if i%3 else "SM_Tyres_01",x,y,0,
              1.15,.82,.11 if i%3 else .31,rng.randrange(180))
    for x in (-52,9,53):
        p.put("SM_StreetLight",x,-16.5,0,1.5,.45,6.7)
    for x in (-46,42):
        p.put("SM_AC_Unit_A_01",x,30,9.38,3.4,2.4,1.95)
    p.signs.extend([("name","WEST PRESS WORKS" if west else "EAST PUMP WORKS",-22,-12.3,3.65),
                    ("dispatch","DISPATCH",45,-12.3,3.8)])
    return p
