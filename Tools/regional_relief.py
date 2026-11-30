"""Crossroads additive landscape heights in map metres. Keep the authored transport grades."""
from array import array
import math
import sys

from biome_layout import smooth


def cascades(plan):
    # Both reaches run toward decreasing northing. Stay upstream of the hydro simulation.
    locations = (("great-lake-inlet", 0, .36, 9.), ("winter-fork", 1, .53, 6.))
    rivers = {river["id"]: river for river in plan["rivers"]}
    for name, segment, fraction, drop in locations:
        river = rivers[name]
        a, b = river["points_m"][segment:segment+2]
        dx, dy = b[0]-a[0], b[1]-a[1]
        length = math.hypot(dx, dy)
        yield dict(id=name+"-falls", river=name, x=a[0]+fraction*dx, y=a[1]+fraction*dy,
                   dx=dx/length, dy=dy/length, half=river["width_m"]/2, drop=drop)


def cascade_offset(fall, x, y):
    dx, dy = x-fall["x"], y-fall["y"]
    along = dx*fall["dx"]+dy*fall["dy"]
    across = abs(dx*fall["dy"]-dy*fall["dx"])
    # A rock sill and plunge pool share a short, steep face. The approach and
    # outflow return to the original channel before meeting the next reach.
    shelf = smooth(-65, -16, along)*(1-smooth(-3, 3, along))
    pool = smooth(-3, 3, along)*(1-smooth(9, 54, along))
    return fall["drop"]*(.68*shelf-.32*pool)*(1-smooth(fall["half"]+2, 33, across))


def write_relief(path, plan, clear):
    width, depth = plan["size_m"]
    n = plan["terrain"]["resolution"]
    # Distance to reserved land, including a one-cell guard for downsampling.
    cols, rows = math.ceil(width/8)+1, math.ceil(depth/8)+1
    sx, sy = width/(cols-1), depth/(rows-1)
    dist = array("f", (999. if clear.allows(i*sx, depth-j*sy) else 0.
                       for j in range(rows) for i in range(cols)))
    diag = math.hypot(sx,sy)
    for step in (1,-1):
        for j in (range(rows) if step==1 else reversed(range(rows))):
            for i in (range(cols) if step==1 else reversed(range(cols))):
                k = j*cols+i
                if 0 <= i-step < cols:
                    dist[k] = min(dist[k],dist[k-step]+sx)
                if 0 <= j-step < rows:
                    other = k-step*cols
                    dist[k] = min(dist[k],dist[other]+sy)
                    for offset in (-1,1):
                        if 0 <= i+offset < cols:
                            dist[k] = min(dist[k],dist[other+offset]+diag)
    cx,cy = plan["downtown_xy_m"]
    farms=[(s["plot_xy_m"],s["footprint_m"]) for s in plan["sites"] if s["kind"]=="ranch" and "footprint_m" in s]
    from airfield_layout import RUNWAY_HALF, RUNWAY_Y
    airfield=plan["facilities"]["airport"]
    runway_y=airfield["y"]+RUNWAY_Y
    for j in range(rows):
        y = depth-j*sy
        for i in range(cols):
            k = j*cols+i
            x = i*sx
            fade = smooth(14,108,dist[k])*smooth(.84,1.45,math.hypot((x-cx)/790,(y-cy)/610))
            folds = math.cos(x/145+y/220+1.35*math.sin(y/360))
            ridge = (.5+.5*folds)**2
            upland=32*ridge+8*math.sin(y/103-x/179)+4*math.cos(x/76+y/68)-5
            # Long, lower southern ridges frame flat fields and the existing runway datum.
            lowland=13*(.5+.5*math.cos(x/235-y/256+math.sin(x/410)))**2+4*math.sin(y/168+x/340)-3
            for (fx,fy),(fw,fd) in farms:
                field_edge=max(abs(x-fx)-fw/2,abs(y-fy)-fd/2)
                lowland *= smooth(15,150,field_edge)
            across=abs(y-runway_y)
            shoulder=smooth(110,255,across)*(1-smooth(260,485,across))
            along=1-smooth(.73*RUNWAY_HALF,RUNWAY_HALF,abs(x-airfield["x"]))
            lowland += 12*shoulder*along
            north=smooth(cy-480,cy+90,y)
            dist[k] = fade*(lowland+(upland-lowland)*north)
    # Upsample the regional form. Evaluate the much narrower waterfall faces at vertex resolution.
    xs = [(min(int(i*(cols-1)/(n-1)),cols-2),i*(cols-1)/(n-1)) for i in range(n)]
    falls = list(cascades(plan))
    encoded = array("H")
    for j in range(n):
        fy = j*(rows-1)/(n-1)
        iy = min(int(fy),rows-2)
        k = iy*cols
        row = [a+(b-a)*(fy-iy) for a,b in zip(dist[k:k+cols],dist[k+cols:k+2*cols])]
        values = [row[ix]+(row[ix+1]-row[ix])*(fx-ix) for ix,fx in xs]
        y = depth*(1-j/(n-1))
        for f in falls:
            if abs(y-f["y"]) < 76:
                for i in range(max(0,int((f["x"]-76)*(n-1)/width)),min(n,math.ceil((f["x"]+76)*(n-1)/width)+1)):
                    values[i] += cascade_offset(f,i*width/(n-1),y)
        encoded.extend(round(32768+128*z) for z in values)
    if sys.byteorder != "little":
        encoded.byteswap()
    path.write_bytes(encoded.tobytes())
