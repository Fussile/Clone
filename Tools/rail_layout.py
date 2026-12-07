"""Crossroads Metro. Coordinates are regional metres, with positive Y pointing north."""
import bisect
import math

LINES = (("North–South", ("south-base", "central", "mall"), (0, 1)),
         ("Crosstown", ("west-factory", "central", "university"), (1, 0)))
LABELS = {"south-base": "South Garrison", "central": "Crossroads Central", "mall": "Regional Mall",
          "west-factory": "West Works", "university": "University"}
ROOM = 16


def alignment(a, b, axis):
    """Straight station throats and a smooth lateral shift between them."""
    distance = math.dist(a, b)
    n = math.ceil(distance/12)
    result = []
    for i in range(n+1):
        t = i/n
        shift = max(0, min(1, (t-.06)/.88))
        shift = shift*shift*(3-2*shift)
        result.append([a[k]+(b[k]-a[k])*(t if axis[k] else shift) for k in (0,1)])
    return result


def bake_metro(plan, height, dry_clear):
    sites = {s["id"]: s for s in plan["sites"]}
    def clear(x,y,r):
        if not dry_clear(x,y,r):
            return False
        for s in (*plan["communications"], *plan["substations"]):
            if "footprint_m" in s and all(abs(p-q)<d/2+r for p,q,d in zip((x,y),s["plot_xy_m"],s["footprint_m"])):
                return False
        for lot in plan["city_lots"]:
            if math.hypot(x-lot["x"],y-lot["y"]) < math.hypot(lot["w"],lot["d"])/2+r:
                return False
        return all(math.hypot(x-p["x"], y-p["y"]) > r+4 for p in plan["grid"]["poles"].values())

    stops = {}
    for ident, label in LABELS.items():
        anchor = plan["downtown_xy_m"] if ident=="central" else sites[ident]["plot_xy_m"]
        for radius in range(0, 321, 6):
            found = False
            for i in range(24):
                angle = i*math.tau/24
                x,y = [round(v+radius*f,2) for v,f in zip(anchor,(math.cos(angle),math.sin(angle)))]
                if clear(x,y,9) and max(abs(height(x+dx,y+dy)-height(x,y)) for dx,dy in ((5,0),(-5,0),(0,5),(0,-5))) < 1:
                    found = True
                    break
            if found:
                break
        else:
            raise ValueError(f"No accessible metro entrance near {label}")
        stops[ident] = dict(id=ident, label=label, xy=[x,y], surface=height(x,y))
    legs, hatches = [], []
    for name, sequence, axis in LINES:
        for start,end in zip(sequence,sequence[1:]):
            a,b = stops[start]["xy"],stops[end]["xy"]
            path = alignment([p+v*ROOM for p,v in zip(a,axis)], [p-v*ROOM for p,v in zip(b,axis)], axis)
            chain = [ROOM]
            for left,right in zip(path,path[1:]):
                chain.append(chain[-1]+math.dist(left,right))
            length = chain[-1]+ROOM
            intervals = max(1,round(length/450))
            leg = dict(id=start+"_"+end, line=name, start=start, end=end, path=path, length=length)
            legs.append(leg)
            for j in range(1,intervals):
                spacing = max(400, min(500, length/intervals))
                target = length/2 + (j-intervals/2)*spacing
                # A short access drift may reach dry ground without shifting the rail alignment.
                for offset in (0, -8, 8, -16, 16, -24, 24):
                    distance = target+offset
                    k = bisect.bisect_right(chain, distance)-1
                    left,right = path[k:k+2]
                    span = chain[k+1]-chain[k]
                    u,v = ((right[i]-left[i])/span for i in (0,1))
                    rx,ry = left[0]+u*(distance-chain[k]),left[1]+v*(distance-chain[k])
                    found = False
                    for reach in range(2,163,4):
                        for side in (1,-1):
                            x,y = rx-side*v*reach,ry+side*u*reach
                            if clear(x,y,2):
                                found = True
                                break
                        if found:
                            break
                    if found:
                        break
                else:
                    raise ValueError(f"No dry manhole along {leg['id']} at {target:.0f} m")
                hatches.append(dict(id=f"{leg['id']}_{j}", leg=leg["id"], distance=distance,
                                    xy=[x,y], rail_xy=[rx,ry], surface=height(x,y), segment=k))
    plant = sites["water-treatment"]
    px,py = plant["plot_xy_m"]
    w,d = plant["footprint_m"]
    candidates = [(px+side*(w/2+margin),py+dy)
                  for margin in range(3,90,3) for side in (-1,1)
                  for dy in (0,-d/3,d/3,-d/2,d/2)]
    # The outlet belongs to the plant yard. clear() also excludes adjacent buildings and roads.
    outlet = next((pt for pt in candidates if clear(*pt,2)), None)
    if outlet is None:
        raise ValueError("No dry maintenance hatch at the wastewater plant")
    leg = next(l for l in legs if l["start"]=="south-base")
    path = leg["path"]
    gates = []
    for target_y in (outlet[1]-105,outlet[1]+105):
        occupied = {h["segment"] for h in hatches if h["leg"]==leg["id"]}
        k = min((i for i in range(len(path)-1) if all(abs(i-j)>1 for j in occupied)),
                key=lambda i:abs((path[i][1]+path[i+1][1])/2-target_y))
        a,b = path[k:k+2]
        length=math.dist(a,b)
        gates.append(dict(segment=k, xy=[(a[0]+b[0])/2+4*(b[1]-a[1])/length,
                                        (a[1]+b[1])/2-4*(b[0]-a[0])/length]))
    sewer = dict(leg=leg["id"], gates=gates, outlet=outlet,
                 gallery_x=max(g["xy"][0] for g in gates)+16)
    hatches.append(dict(id="wastewater_outfall",leg="sewer",xy=outlet,surface=height(*outlet)))
    return dict(stops=stops, legs=legs, hatches=hatches, sewer=sewer)
