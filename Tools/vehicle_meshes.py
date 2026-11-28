"""Build the scooter's serviceable meshes and single-mesh distant vehicle proxies."""
import math
from pathlib import Path
import runpy
import struct


def mesh_writer(path, segments, color, write):
    positions, normals = [], []

    def face(a, b, c):
        u, v = [[q-p for p, q in zip(a, end)] for end in (b, c)]
        n = [u[1]*v[2]-u[2]*v[1], u[2]*v[0]-u[0]*v[2], u[0]*v[1]-u[1]*v[0]]
        magnitude = math.sqrt(sum(x*x for x in n))
        for pt in (a, b, c):
            positions.append(tuple(x*.01 for x in pt))
            normals.append(tuple(x/magnitude for x in n))

    for a, b, radius, sides in segments:
        axis = [q-p for p, q in zip(a, b)]
        length = math.sqrt(sum(x*x for x in axis))
        x, y, z = [v/length for v in axis]
        h = math.hypot(x, y)
        u = (-y/h, x/h, 0) if h else (1, 0, 0)
        v = (y*u[2]-z*u[1], z*u[0]-x*u[2], x*u[1]-y*u[0])
        rings = [[tuple(p+radius*(m*math.cos(i*math.tau/sides)+n*math.sin(i*math.tau/sides))
                        for p, m, n in zip(end, u, v)) for i in range(sides)] for end in (a, b)]
        low, high = rings
        for i in range(sides):
            j = (i+1) % sides
            face(low[i],low[j],high[j]); face(low[i],high[j],high[i])
            face(a,low[j],low[i]); face(b,high[i],high[j])
    size = len(positions)*12
    binary = b''.join(struct.pack('<3f',*row) for rows in (positions,normals) for row in rows)
    doc = dict(asset={'version':'2.0'}, scene=0, scenes=[{'nodes':[0]}], nodes=[{'mesh':0}],
               meshes=[{'primitives':[{'attributes':{'POSITION':0,'NORMAL':1},'material':0}]}],
               materials=[{'pbrMetallicRoughness':{'baseColorFactor':[*color,1],'roughnessFactor':.68}}],
               buffers=[{}], bufferViews=[dict(buffer=0,byteOffset=i*size,byteLength=size) for i in range(2)],
               accessors=[dict(bufferView=i,componentType=5126,count=len(rows),type='VEC3',
                               min=list(map(min,zip(*rows))),max=list(map(max,zip(*rows))))
                          for i,rows in enumerate((positions,normals))])
    write(path,doc,binary)


def prepare(directory, tools):
    glb = runpy.run_path(str(tools/'prepare_sidearm_glb.py'))
    write = glb['write_glb']
    # Source coordinates are glTF metres after export, with Y up. Actor origin is 53 cm above ground.
    frame = [((-43,-38,z),(39,-38,z),3.8,8) for z in (-5,0,5)]
    frame += [((35,-38,0),(45,-28,0),4,8),((-46,-42,0),(-35,-36,0),3,8)]
    bar = [((45,-42,0),(32,49,0),2.7,10),((32,49,-23),(32,49,23),2.6,10)]
    battery = [((-25,-44,z),(24,-44,z),3.6,6) for z in (-4,1,5)]
    def wheel(radius,steps,spokes):
        rim = [(radius*math.cos(i*math.tau/steps),radius*math.sin(i*math.tau/steps),0) for i in range(steps)]
        rods = [(rim[i],rim[(i+1)%steps],2.6,5) for i in range(steps)]
        return rods + [((0,0,0),rim[i],1.1,4) for i in range(0,steps,steps//spokes)]
    def shifted(rods,x,y):
        return [((a[0]+x,a[1]+y,a[2]),(b[0]+x,b[1]+y,b[2]),r,n) for a,b,r,n in rods]
    basket = []
    for height in (15,32):
        for x in (39,57):
            basket.append(((x,height,-15),(x,height,15),.9,5))
        for z in (-15,15):
            basket.append(((39,height,z),(57,height,z),.9,5))
    for z in (-15,-5,5,15):
        basket.extend([((39,32,z),(39,15,z),.7,5),((39,15,z),(57,15,z),.7,5),((57,15,z),(57,32,z),.7,5)])
    for name, rods, color in [('ScooterBasket',basket,(.14,.15,.16)),('ScooterFrame',frame,(.12,.28,.24)),('ScooterBars',bar,(.19,.22,.23)),
                              ('ScooterBattery',battery,(.07,.08,.085)),('ScooterWheel',wheel(9,24,6),(.045,.05,.05))]:
        mesh_writer(directory/(name+'.glb'),rods,color,write)
    for bike in (True,False):
        span, height, radius = (54,-20,31) if bike else (45,-42,9)
        outline = [((-54,-20,0),(-20,34,0),2,4),((-20,34,0),(36,30,0),2,4),
                   ((-4,-27,0),(36,30,0),2,4),((-54,-20,0),(-4,-27,0),2,4),
                   ((-4,-27,0),(-20,34,0),2,4),((54,-20,0),(36,42,0),2,4),
                   ((36,42,-18),(36,42,18),2,4)] if bike else [frame[1],*bar]
        for x in (-span,span):
            outline += shifted(wheel(radius,8,2),x,height)
        mesh_writer(directory/('BicycleHLOD.glb' if bike else 'ScooterHLOD.glb'),outline,(.14,.16,.16),write)
    return glb
