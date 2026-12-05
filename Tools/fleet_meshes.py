"""Author the modular test fleet and its merged distance meshes in glTF metres."""
import math
import tarfile
import struct

# Geometry is authored in forward, right, up centimetres.
ALLOY, DARK, PAINT, SEAT = (
    (.34,.38,.37),(.08,.10,.10),(.22,.29,.19),(.12,.085,.055))


class Surface:
    def __init__(self, distant=False):
        self.faces = {}
        self.distant = distant

    def face(self, color, *points):
        self.faces.setdefault(color, []).extend(points[i] for i in (0,1,2))
        if len(points)==4:
            self.faces[color].extend(points[i] for i in (0,2,3))

    def box(self, center, size, color):
        pts=[tuple(c+(1 if n&(1<<i) else -1)*s/2 for i,(c,s) in enumerate(zip(center,size))) for n in range(8)]
        for ids in ((0,4,6,2),(1,3,7,5),(0,1,5,4),(2,6,7,3),(0,2,3,1),(4,5,7,6)):
            self.face(color,*(pts[i] for i in ids))

    def rod(self, a, b, radius, color, sides=12):
        def cross(u,v): return (u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
        def unit(v): return tuple(i/math.sqrt(sum(x*x for x in v)) for i in v)
        axis=unit(tuple(y-x for x,y in zip(a,b)))
        u=unit(cross(axis,(0,0,1) if abs(axis[2])<.9 else (0,1,0)))
        v=cross(axis,u)
        n=min(sides,6) if self.distant else sides
        def ring(p,i):
            ang=i*math.tau/n
            return tuple(x+radius*(y*math.cos(ang)+z*math.sin(ang)) for x,y,z in zip(p,u,v))
        for i in range(n):
            lo,hi=ring(a,i),ring(b,i)
            ne,up=ring(a,i+1),ring(b,i+1)
            self.face(color,lo,ne,up,hi)
            self.face(color,a,ne,lo)
            self.face(color,b,hi,up)

    def export(self,path,write):
        attrs=[];views=[];buf=bytearray();mats=[];prims=[]
        def channel(rows):
            offset=len(buf)
            for row in rows: buf.extend(struct.pack('<3f',*row))
            views.append(dict(buffer=0,byteOffset=offset,byteLength=len(buf)-offset))
            attrs.append(dict(bufferView=len(views)-1,componentType=5126,type="VEC3",count=len(rows),
                              min=list(map(min,zip(*rows))),max=list(map(max,zip(*rows)))))
            return len(attrs)-1
        for color,verts in self.faces.items():
            # glTF uses Y up, Z toward the viewer.
            points=[(x*.01,z*.01,-y*.01) for x,y,z in verts]; normals=[]
            for i in range(0,len(points),3):
                a,b,c=points[i:i+3]
                x,y,z=(q-p for p,q in zip(a,b));u,v,w=(q-p for p,q in zip(a,c))
                n=(y*w-z*v,z*u-x*w,x*v-y*u);length=math.sqrt(sum(t*t for t in n))
                normals.extend([tuple(t/length for t in n)]*3)
            prims.append(dict(attributes=dict(POSITION=channel(points),NORMAL=channel(normals)),material=len(mats)))
            mats.append(dict(pbrMetallicRoughness=dict(baseColorFactor=[*color,1],metallicFactor=.6 if color==ALLOY else .13,roughnessFactor=.55)))
        doc=dict(asset={'version':'2.0'},scene=0,scenes=[{'nodes':[0]}],nodes=[{'mesh':0}],meshes=[{'name':path.stem,'primitives':prims}],
                 materials=mats,accessors=attrs,bufferViews=views,buffers=[{}])
        write(path,doc,buf)


FLEET = {
    "Dirtbike": ("Frame","Wheel0","Wheel1","Controls","Drive","HLOD"),
    "Pickup": ("Frame","Wheel0","Wheel1","Wheel2","Wheel3","Controls","Drive","HLOD"),
    "ScrapHeli": ("Frame","Rotor0","Rotor1","Skids","Drive","HLOD"),
    "Quadrotor": ("Frame","Rotor0","Rotor1","Rotor2","Rotor3","Skids","Drive","HLOD"),
}


def quadrotor(distant):
    pieces={}
    def part(tag):
        mesh=Surface(distant)
        pieces[tag]=mesh
        return mesh
    body=part("Frame")
    body.box((0,0,-3),(105,69,11),PAINT)
    body.box((0,0,7),(46,49,8),SEAT)
    body.box((-26,0,27),(8,51,43),SEAT)
    for y in (-32,32):
        body.rod((-37,y,0),(-32,y,80),3,DARK)
        body.rod((-32,y,80),(43,y,56),3,DARK)
        body.rod((43,y,56),(55,y,0),3,DARK)
        body.rod((8,y,8),(31,y,28),2,ALLOY)
    body.box((38,0,34),(15,43,8),DARK)
    gear=part("Skids")
    for y in (-53,53):
        gear.rod((-82,y,-54),(85,y,-54),4.2,ALLOY)
        for x in (-36,40):
            gear.rod((x,y,-53),(x,y*.5,-3),3,ALLOY)
    drive=part("Drive")
    drive.box((-44,0,21),(41,50,35),DARK)
    for index,(x,y) in enumerate((x,y) for x in (-94,94) for y in (-104,104)):
        body.rod((x*.22,y*.2,0),(x,y,45),4.5,ALLOY)
        body.rod((x*.45,y*.2,5),(x,y,41),2.3,DARK)
        body.rod((x,y,37),(x,y,46),8,DARK)
        rotor=part("Rotor"+str(index))
        rotor.box((x,y,47),(104,9,3),DARK)
        rotor.box((x,y,47),(8,103,3),DARK)
        rotor.box((x,y,47),(10,10,6),ALLOY)
    return pieces


def prepare(source,directory,write):
    for name in FLEET:
        with tarfile.open(source/(name+".tar.xz"),"r:xz") as pack:
            for tag in FLEET[name]:
                if name=="Quadrotor" and not tag.startswith("Rotor"):
                    continue
                filename=name+tag+".glb"
                with pack.extractfile(filename) as asset:
                    (directory/filename).write_bytes(asset.read())
    for tag,mesh in quadrotor(False).items():
        if not tag.startswith("Rotor"):
            mesh.export(directory/("Quadrotor"+tag+".glb"),write)
    proxy=Surface(True)
    for mesh in quadrotor(True).values():
        for color,verts in mesh.faces.items():
            proxy.faces.setdefault(color,[]).extend(verts)
    proxy.export(directory/"QuadrotorHLOD.glb",write)
    motor=Surface()
    motor.box((0,0,0),(28,12,15),DARK)
    for x in (-11,-7,-3,1,5,9):
        motor.box((x,0,0),(1,13,16),ALLOY)
    motor.export(directory/"ConversionMotor.glb",write)
