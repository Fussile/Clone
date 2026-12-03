"""Fit donor geometry in the survivor's glTF bind space (metres, Y up)."""
import copy
import math
import struct

# Width, height, depth and centre in the survivor's 1.75 m standing pose.
FITS = {
    "Helmet": ((.26,.24,.27),(0,1.68,0)),
    "Face": ((.205,.25,.19),(0,1.60,.075)),
    "Eyes": ((.21,.11,.15),(0,1.645,.13)),
    "Hands": ((.15,.105,.115),(-.76,1.385,-.105)),
    "Belt": ((.39,.10,.29),(0,1.015,0)),
    "Vest": ((.49,.49,.34),(0,1.28,0)),
    "Torso": ((1.49,.62,.355),(0,1.23,0)),
    "Legs": ((.46,1.01,.34),(0,.54,0)),
    "Body": ((1.49,1.48,.36),(0,.805,0)),
}


def read_rows(doc, binary, idx, fmt):
    acc = doc["accessors"][idx]
    view = doc["bufferViews"][acc["bufferView"]]
    row = struct.Struct("<"+fmt)
    offset = view.get("byteOffset",0) + acc.get("byteOffset",0)
    return [row.unpack_from(binary, offset+i*view.get("byteStride",row.size)) for i in range(acc["count"])]


def append(doc, binary, rows, fmt, kind, component):
    row = struct.Struct("<"+fmt)
    binary.extend(bytes(-len(binary)%4))
    offset = len(binary)
    binary.extend(b"".join(row.pack(*values) for values in rows))
    views = doc["bufferViews"]
    views.append(dict(buffer=0,byteOffset=offset,byteLength=len(binary)-offset))
    access = dict(bufferView=len(views)-1,componentType=component,count=len(rows),type=kind)
    if kind == "VEC3":
        access.update(min=list(map(min,zip(*rows))),max=list(map(max,zip(*rows))))
    doc["accessors"].append(access)
    return len(doc["accessors"])-1


class Survivor:
    def __init__(self, doc, binary):
        self.doc = doc
        attrs = doc["meshes"][0]["primitives"][0]["attributes"]
        self.points = read_rows(doc,binary,attrs["POSITION"],"3f")
        self.joints = read_rows(doc,binary,attrs["JOINTS_0"],"4B")
        self.weights = read_rows(doc,binary,attrs["WEIGHTS_0"],"4f")
        self.bind = read_rows(doc,binary,doc["skins"][0]["inverseBindMatrices"],"16f")
        def build(ids, axis):
            if not ids:
                return None
            ids.sort(key=lambda i:self.points[i][axis])
            m = len(ids)//2
            return ids[m],axis,build(ids[:m],(axis+1)%3),build(ids[m+1:],(axis+1)%3)
        self.tree = build(list(range(len(self.points))),0)

    def nearest(self, p):
        best, distance = 0, math.inf
        def visit(node):
            nonlocal best, distance
            if node is None:
                return
            i,axis,left,right = node
            q = self.points[i]
            d = (p[0]-q[0])**2+(p[1]-q[1])**2+(p[2]-q[2])**2
            if d < distance:
                best, distance = i,d
            delta = p[axis]-q[axis]
            visit(left if delta < 0 else right)
            if delta*delta <= distance:
                visit(right if delta < 0 else left)
        visit(self.tree)
        return best


def fit(body, doc, binary, slot):
    primitives = doc["meshes"][0]["primitives"]
    positions = [read_rows(doc,binary,p["attributes"]["POSITION"],"3f") for p in primitives]
    axes = list(zip(*(p for group in positions for p in group)))
    dims, center = FITS[slot]
    scales = [size/max(max(a)-min(a),1e-6) for size,a in zip(dims,axes)]
    mid = [(min(a)+max(a))/2 for a in axes]
    skin = copy.deepcopy(body.doc["skins"][0])
    doc["nodes"] = copy.deepcopy(body.doc["nodes"])
    doc["scenes"] = copy.deepcopy(body.doc["scenes"])
    doc["scene"] = 0
    doc["skins"] = [skin]
    skin["inverseBindMatrices"] = append(doc,binary,body.bind,"16f","MAT4",5126)
    rigid = {"Helmet":"Head","Face":"Head","Eyes":"Head","Belt":"Hips","Hands":"RightHand"}.get(slot)
    joint = next((i for i,n in enumerate(skin["joints"]) if doc["nodes"][n]["name"]==rigid),None)
    for prim, points in zip(primitives,positions):
        attrs = prim["attributes"]
        fitted = [tuple((v-m)*s+c for v,m,s,c in zip(p,mid,scales,center)) for p in points]
        attrs["POSITION"] = append(doc,binary,fitted,"3f","VEC3",5126)
        if "NORMAL" in attrs:
            normals = []
            for n in read_rows(doc,binary,attrs["NORMAL"],"3f"):
                v = [x/s for x,s in zip(n,scales)]
                length = max(math.hypot(*v),1e-8)
                normals.append(tuple(x/length for x in v))
            attrs["NORMAL"] = append(doc,binary,normals,"3f","VEC3",5126)
        attrs.pop("TANGENT",None)
        if joint is None:
            nearest = [body.nearest(p) for p in fitted]
            joints = [body.joints[i] for i in nearest]
            weights = [body.weights[i] for i in nearest]
        else:
            joints = [(joint,0,0,0)]*len(points)
            weights = [(1,0,0,0)]*len(points)
        attrs["JOINTS_0"] = append(doc,binary,joints,"4B","VEC4",5121)
        attrs["WEIGHTS_0"] = append(doc,binary,weights,"4f","VEC4",5126)
        if slot == "Hands":
            # Mirror the right glove, including winding and lighting, onto the left hand.
            other = copy.deepcopy(prim)
            left = other["attributes"]
            left["POSITION"] = append(doc,binary,[(-x,y,z) for x,y,z in fitted],"3f","VEC3",5126)
            if "NORMAL" in left:
                left["NORMAL"] = append(doc,binary,[(-x,y,z) for x,y,z in normals],"3f","VEC3",5126)
            left_joint = next(i for i,n in enumerate(skin["joints"]) if doc["nodes"][n]["name"]=="LeftHand")
            left["JOINTS_0"] = append(doc,binary,[(left_joint,0,0,0)]*len(points),"4B","VEC4",5121)
            index = prim["indices"]
            code = {5121:"B",5123:"H",5125:"I"}[doc["accessors"][index]["componentType"]]
            indices = read_rows(doc,binary,index,code)
            indices[1::3],indices[2::3] = indices[2::3],indices[1::3]
            other["indices"] = append(doc,binary,indices,code,"SCALAR",doc["accessors"][index]["componentType"])
            primitives.append(other)
    binary.extend(bytes(-len(binary)%4))
