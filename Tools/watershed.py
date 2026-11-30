"""Fit Crossroads water splines to the imported Landscape samples, in map metres."""
import math


def segment_distance(x, y, a, b):
    dx, dy = b[0]-a[0], b[1]-a[1]
    t = max(0., min(1., ((x-a[0])*dx + (y-a[1])*dy) / max(.0001, dx*dx+dy*dy)))
    return math.hypot(x-a[0]-t*dx, y-a[1]-t*dy)


def bank_distance(lake,x,y):
    cx,cy=lake["center"]
    dx,dy=x-cx,y-cy
    # The native lake boundary is a star polygon sampled at equal angles in ellipse coordinates.
    # Intersect this ray with its actual edge, including indented bays.
    rim=lake["points"]
    rx,ry=lake["radii"]
    index=(math.atan2(dy/ry,dx/rx)%math.tau)*len(rim)/math.tau
    i=math.floor(index)%len(rim)
    a,b=rim[-1-i],rim[-1-((i+1)%len(rim))]
    ax,ay=a[0]-cx,a[1]-cy
    ex,ey=b[0]-a[0],b[1]-a[1]
    radius=math.hypot(dx,dy)
    if radius<.001:
        return -min(lake["radii"])
    cross=(dx*ey-dy*ex)/radius
    return radius-(ax*ey-ay*ex)/max(.000001,cross)


def watershed(plan, height):
    channels = [(a,b,r["width_m"]/2) for r in plan["rivers"]
                for a,b in zip(r["points_m"],r["points_m"][1:])]
    lakes = []
    for lake in plan["lakes"]:
        x,y = lake["xy_m"]
        rx,ry = lake["radii_m"]
        # A narrow channel or hand-cut hole at the centre must not set a whole lake's datum.
        floor_samples = sorted(height(x+rx*r*math.cos(a*math.tau/16), y+ry*r*math.sin(a*math.tau/16))
                               for r in (.24,.52,.76) for a in range(16))
        level = floor_samples[len(floor_samples)*3//4]+3.
        rim, banks = [], []
        samples = max(72, math.ceil(math.tau*max(rx,ry)/6))
        for i in range(samples):
            angle = math.tau*i/samples
            dx,dy = rx*math.cos(angle),ry*math.sin(angle)
            r = math.hypot(dx,dy)
            dx,dy = dx/r,dy/r
            # Seek the local bank. Beyond this band a low ray may enter a different valley.
            lo = .7*r
            hi = lo
            while hi < r+26 and height(x+dx*hi,y+dy*hi) < level+.18:
                lo,hi = hi,hi+2
            open_bank = height(x+dx*hi,y+dy*hi) < level+.18
            if open_bank:
                end = r+3*math.sin(5*angle)+2*math.cos(9*angle)
            else:
                for _ in range(8):
                    mid = (lo+hi)/2
                    if height(x+dx*mid,y+dy*mid) < level+.18:
                        lo = mid
                    else:
                        hi = mid
                end = hi
            px,py = x+dx*end,y+dy*end
            rim.append((px,py,level))
            # On low ground close the basin with a walkable sediment bank. Taper it
            # down at stream mouths so inflows are never dammed by the bank mesh.
            clearance = min(segment_distance(px,py,a,b)-half for a,b,half in channels)
            taper = max(0., min(1., clearance/6))
            row = []
            for offset, crest in ((-8,-2.),(-3,-.55),(1,.36),(5,.5),(12,-.3)):
                sx,sy = px+dx*offset,py+dy*offset
                bed = height(sx,sy)-.25
                weight = taper if open_bank and offset not in (-8,12) else 0.
                row.append((sx,sy,bed+weight*max(0.,level+crest-bed)))
            banks.append(row)
        # Map north is flipped when converting to UE world Y. Native lake fill needs positive world winding.
        lakes.append(dict(id=lake["id"], center=(x,y), radii=(rx,ry), z=level, points=rim[::-1], banks=banks))

    def waterline(x,y):
        bed = height(x,y)
        distance,level = min((bank_distance(l,x,y),l["z"]) for l in lakes)
        # Keep the river just below its receiving lake while it is inside the rim.
        if distance<=0:
            return level-.12
        t = min(1., distance/24)
        blended=level-.12+(bed+2.4-level+.12)*t*t*(3-2*t)
        return max(bed+min(1.15,distance*.22),blended)

    rivers = []
    for river in plan["rivers"]:
        pts = river["points_m"]
        line = []
        for a,b in zip(pts,pts[1:]):
            count = math.ceil(math.dist(a,b)/18.)
            for j in range(count):
                x,y = (a[k]+(b[k]-a[k])*j/count for k in range(2))
                line.append((x,y,waterline(x,y)))
        line.append((*pts[-1],waterline(*pts[-1])))
        # Give the simulation its own bounded source and sink. Adjacent reaches
        # share endpoints, elevations and widths.
        reaches = [(river["id"],line)]
        if river["id"] == "great-lake-inlet" and len(line)>12:
            intake = plan["hydro_intake"][:2]
            nearest = min(range(len(line)),key=lambda i:math.dist(line[i][:2],intake))
            start = max(1,min(nearest-3,len(line)-9))
            end = start+7
            reaches = [(river["id"]+"-head",line[:start+1]), ("hydro-bend",line[start:end+1]),
                       (river["id"],line[end:])]
        for name,points in reaches:
            # Preserve the footprint and endpoint keys of the locally baked simulation.
            if name != "hydro-bend":
                fitted = [points[0]]
                for a,b in zip(points,points[1:]):
                    count = max(1,math.ceil(math.dist(a[:2],b[:2])/4.))
                    for j in range(1,count):
                        x = a[0]+(b[0]-a[0])*j/count
                        y = a[1]+(b[1]-a[1])*j/count
                        reference = waterline(x,y)
                        if abs(reference-(a[2]+(b[2]-a[2])*j/count))>.15:
                            fitted.append((x,y,reference))
                    fitted.append(b)
                points = fitted
            rivers.append(dict(id=name, points=points, half_width=river["width_m"]/2,
                               depths=[max(.3,p[2]-height(*p[:2])) for p in points]))
    return lakes,rivers
