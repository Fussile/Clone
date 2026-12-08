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
        self.normals = read_rows(doc,binary,attrs["NORMAL"],"3f")
        self.joints = read_rows(doc,binary,attrs["JOINTS_0"],"4B")
        self.weights = read_rows(doc,binary,attrs["WEIGHTS_0"],"4f")
        self.bind = read_rows(doc,binary,doc["skins"][0]["inverseBindMatrices"],"16f")
        def build(ids, axis):
            if not ids:
                return None
            ids.sort(key=lambda i:self.points[i][axis])
            m = len(ids)//2
            return ids[m],axis,build(ids[:m],(axis+1)%3),build(ids[m+1:],(axis+1)%3)
        prim = doc["meshes"][0]["primitives"][0]
        idx = prim["indices"]
        fmt = {5121:"B",5123:"H",5125:"I"}[doc["accessors"][idx]["componentType"]]
        self.faces = [i for i, in read_rows(doc,binary,idx,fmt)]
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


# Some donors are shop displays. Fit one garment at a time in its own frame.
OUTFIT_PARTS = {
    "clothes_jackets_pack": [("Torso", (1, 2))],
    "tactical_clothing_asset_pack": [("Torso", (0,)), ("Legs", (2,))],
    "clothing_and_character_kit_1_0_cc0": [("Torso", (5, 6)), ("Legs", (39,))],
    "ww2_soviet_uniform": [("Torso", (2,)), ("Legs", (2,))],
}

def fit(body, doc, binary, slot, item=""):
    mesh = doc["meshes"][0]
    original = mesh["primitives"]
    parts = OUTFIT_PARTS.get(item, [(slot, range(len(original)))])
    result = []
    for piece, indices in parts:
        if piece != slot:
            continue
        mesh["primitives"] = [original[i] for i in indices]
        fit_piece(body, doc, binary, piece, item)
        result.extend(mesh["primitives"])
    mesh["primitives"] = result
    # The survivor scene groups the skin and skeleton under an identity node.
    # Interchange expects the skinned mesh itself at scene level.
    roots = doc["scenes"][doc["scene"]]["nodes"]
    for root in list(roots):
        group = doc["nodes"][root]
        if any(k in group for k in ("matrix","rotation","translation","scale")):
            continue
        for child in list(group.get("children", [])):
            if "skin" in doc["nodes"][child]:
                group["children"].remove(child)
                roots.append(child)
    for index, material in enumerate(doc.get("materials", [])):
        if material.get("name", "").lower() in ("null", "none", ""):
            material["name"] = f"FabricSlot_{index}"


def cut_fabric(body, doc, binary, slot, item, originals, positions):
    # Tailor the unsupported A-pose and hanging garments directly on the player's
    # bind surface. Use its exact weights, including at the shoulder and crotch.
    # Project the donor's UV charts onto the new cut to retain each textile.
    faces = []
    for prim, points in zip(originals, positions):
        attrs = prim["attributes"]
        if "TEXCOORD_0" not in attrs:
            continue
        tex = read_rows(doc,binary,attrs["TEXCOORD_0"],"2f")
        idx = prim["indices"]
        fmt = {5121:"B",5123:"H",5125:"I"}[doc["accessors"][idx]["componentType"]]
        ids = [i for i, in read_rows(doc,binary,idx,fmt)]
        for a,b,c in zip(ids[::3],ids[1::3],ids[2::3]):
            faces.append((prim["material"], [points[a],points[b],points[c]], [tex[a],tex[b],tex[c]]))
    if not faces:
        return False
    axes = list(zip(*(point for _,tri,_ in faces for point in tri)))
    low = [min(a) for a in axes]
    extent = [max(a)-v or 1. for a,v in zip(axes,low)]
    # The donor atlas and the fitted pattern share a normalized front/side space.
    # Index donor triangles into cells. Preserve a single UV island per output triangle.
    grid = {}
    for mat,tri,uv in faces:
        pts = [tuple((v-m)/r for v,m,r in zip(q,low,extent)) for q in tri]
        center = tuple(sum(a)/3 for a in zip(*pts))
        cell = tuple(int(v*8) for v in center)
        grid.setdefault(cell,[]).append((center,mat,pts,uv))
    cache = {}
    def fabric(q):
        key = tuple(int(v*8) for v in q)
        if key not in cache:
            cache[key] = [v for k,bin in grid.items() if max(abs(i-j) for i,j in zip(k,key)) <= 1 for v in bin]
            if not cache[key]:
                nearest = min(grid,key=lambda k:sum((i-j)**2 for i,j in zip(k,key)))
                cache[key] = grid[nearest]
        return min(cache[key],key=lambda f:sum((i-j)**2 for i,j in zip(f[0],q)))

    short = item in ("polo_shirt","poncho")
    wrist = .38 if short else .654
    top = slot != "Legs"
    y0 = .089 if slot in ("Legs","Body") else .992
    y1 = 1.038 if slot=="Legs" else 1.505
    thick = .024 if item in ("bomber_jacket","clothes_jackets_pack","poncho") else .014
    if slot == "Legs":
        thick = .012
    groups = {}
    def uv_space(q):
        x,y,z = q
        if slot=="Hands":
            return ((abs(x)-.646)/.238, (y-1.33)/.09, (z+.16)/.13)
        if item == "ww2_soviet_uniform":
            # Both pieces share a single full-length donor atlas.
            return ((x/.654+1)*.5, (y-.089)/(1.505-.089), (z+.165)/.32)
        return ((x/(wrist if top else .26)+1)*.5, (y-y0)/(y1-y0), (z+.165)/.32)
    def interpolate(a,b,t):
        point = tuple(x+(y-x)*t for x,y in zip(a[0],b[0]))
        n = tuple(x+(y-x)*t for x,y in zip(a[1],b[1]))
        length = max(1e-8,math.hypot(*n))
        amounts = {}
        for vert,k in ((a,1-t),(b,t)):
            for j,w in zip(vert[2],vert[3]):
                amounts[j] = amounts.get(j,0.)+k*w
        weights = sorted(amounts.items(), key=lambda e:-e[1])[:4]
        weights += [(0,0.)]*(4-len(weights))
        total = sum(w for _,w in weights)
        return point,tuple(x/length for x in n),tuple(j for j,_ in weights),tuple(w/total for _,w in weights)
    def clip(poly,plane):
        result=[]
        for i,b in enumerate(poly):
            a=poly[i-1]
            da,db=plane(a[0]),plane(b[0])
            if (da>=0)!=(db>=0):
                result.append(interpolate(a,b,da/(da-db)))
            if db>=0:
                result.append(b)
        return result
    if slot=="Hands":
        planes=[lambda p:abs(p[0])-.652]
    else:
        planes=[lambda p:p[1]-y0, lambda p:y1-p[1]]
        if top:
            planes.extend([lambda p:wrist-abs(p[0]),lambda p:1.455+.050*min(1.,abs(p[0])/.077)-p[1]])
    for indices in zip(body.faces[::3],body.faces[1::3],body.faces[2::3]):
        poly = [(body.points[i],body.normals[i],body.joints[i],body.weights[i]) for i in indices]
        for plane in planes:
            poly=clip(poly,plane)
            if not poly: break
        if len(poly)<3: continue
        samples=[v for i in range(1,len(poly)-1) for v in (poly[0],poly[i],poly[i+1])]
        pts=[v[0] for v in samples]
        coords = [uv_space(q) for q in pts]
        q = tuple(sum(a)/len(coords) for a in zip(*coords))
        _,mat,tri,uv = fabric(q)
        out = groups.setdefault(mat, ([],[],[],[],[]))
        e1,e2 = [[v-u for u,v in zip(tri[0],v)] for v in tri[1:]]
        def dot(a,b): return sum(x*y for x,y in zip(a,b))
        aa,ab,bb = dot(e1,e1),dot(e1,e2),dot(e2,e2)
        det = aa*bb-ab*ab
        for (point,n,joints,weights),v in zip(samples,coords):
            delta = [x-y for x,y in zip(v,tri[0])]
            u = (bb*dot(delta,e1)-ab*dot(delta,e2))/det if det>1e-12 else 0.
            w = (aa*dot(delta,e2)-ab*dot(delta,e1))/det if det>1e-12 else 0.
            u,w = max(0.,min(1.,u)),max(0.,min(1.,w))
            total = max(1.,u+w)
            out[2].append(tuple(uv[0][k]+(u*(uv[1][k]-uv[0][k])+w*(uv[2][k]-uv[0][k]))/total for k in range(2)))
            x,y,z=point
            allowance = thick
            if slot=="Hands":
                allowance=.004
            elif item in ("bomber_jacket","clothes_jackets_pack","fleece_jacket"):
                # Gather the outer fabric back in around the cuffs and waistband.
                easing = max(0.,min(1.,(wrist-abs(x))/.05,(y-y0)/.075))
                allowance += .018*easing
            elif item=="vetements_cargo_jeans_wide_leg_track_pants":
                allowance += .035*max(0.,min(1.,(1.02-y)/.22))
            elif item=="poncho":
                allowance += .053*max(0.,min(1.,(1.45-y)/.35))
            out[0].append(tuple(v+allowance*t for v,t in zip(point,n)))
            out[1].append(n)
            out[3].append(joints)
            out[4].append(weights)
    result=[]
    for mat,(pts,normals,uv,js,ws) in groups.items():
        attrs={"POSITION":append(doc,binary,pts,"3f","VEC3",5126),"NORMAL":append(doc,binary,normals,"3f","VEC3",5126),
               "TEXCOORD_0":append(doc,binary,uv,"2f","VEC2",5126),"JOINTS_0":append(doc,binary,js,"4B","VEC4",5121),
               "WEIGHTS_0":append(doc,binary,ws,"4f","VEC4",5126)}
        result.append(dict(material=mat,attributes=attrs,indices=append(doc,binary,[(i,) for i in range(len(pts))],"I","SCALAR",5125)))
    doc["meshes"][0]["primitives"] = result
    return True


def fit_piece(body, doc, binary, slot, item):
    primitives = doc["meshes"][0]["primitives"]
    positions = [read_rows(doc,binary,p["attributes"]["POSITION"],"3f") for p in primitives]
    axes = list(zip(*(p for group in positions for p in group)))
    dims, center = FITS[slot]
    if slot == "Torso":
        # Long sleeves terminate at the wrist. Short sleeves and capes retain their cut.
        width = {"polo_shirt": .79, "poncho": .99}.get(item, 1.32)
        dims = (width, .56, .31)
        center = (0., 1.245, -.023)
    if slot == "Vest":
        dims, center = (.398, .455, .35), (0., 1.287, -.02)
    if slot == "Legs":
        dims, center = (.50, .94, .30), (0., .555, -.01)
    if slot == "Body":
        dims, center = (.81, 1.45, .32), (0., .79, -.015)
    if slot == "Helmet":
        full = item in ("motorcycle_helmet_full_face", "gas_mask_and_helmet_easterneuropean")
        dims, center = ((.22, .27, .25), (0., 1.636, .008)) if full else ((.217, .18, .245), (0., 1.687, .008))
    if slot == "Eyes":
        dims, center = (.18, .088, .12), (0., 1.635, .115)
    if slot == "Face":
        dims, center = (.176, .208, .176), (0., 1.606, .071)
    scales = [size/max(max(a)-min(a),1e-6) for size,a in zip(dims,axes)]
    mid = [(min(a)+max(a))/2 for a in axes]
    skin = copy.deepcopy(body.doc["skins"][0])
    doc["nodes"] = copy.deepcopy(body.doc["nodes"])
    doc["scenes"] = copy.deepcopy(body.doc["scenes"])
    doc["scene"] = 0
    doc["skins"] = [skin]
    skin["inverseBindMatrices"] = append(doc,binary,body.bind,"16f","MAT4",5126)
    if slot in ("Torso", "Body", "Legs", "Hands") and cut_fabric(body,doc,binary,slot,item,primitives,positions):
        return
    rigid = {"Helmet":"Head","Face":"Head","Eyes":"Head","Belt":"Hips","Hands":"RightHand"}.get(slot)
    joint = next((i for i,n in enumerate(skin["joints"]) if doc["nodes"][n]["name"]==rigid),None)
    def normalize(p):
        return tuple((v-m)*s+c for v,m,s,c in zip(p,mid,scales,center))

    # Follow the sleeve centreline in the actual donor. Several jackets were
    # scanned with lowered arms, while the survivor bind pose has level arms.
    bands = {}
    if slot == "Torso":
        for group in positions:
            for point in group:
                x,y,z = normalize(point)
                bands.setdefault(round(x/.035), []).append((y,z))
    def tailor(point):
        x,y,z = normalize(point)
        if bands and abs(x) > .15:
            section = bands[round(x/.035)]
            lo,hi = [tuple(fn(a) for a in zip(*section)) for fn in (min,max)]
            blend = min(1., (abs(x)-.15)/.12)
            for_y = 1.405 - .035*abs(x)
            for_z = -.052 - .068*abs(x)
            y += blend*(for_y-(lo[0]+hi[0])*.5)
            z += blend*(for_z-(lo[1]+hi[1])*.5)
        if slot in ("Torso","Legs","Body","Vest","Belt","Hands","Helmet","Face","Eyes"):
            # Project penetrating vertices to the outside of the skinned surface.
            # Clearance is measured in metres and includes room for the shirt under a vest.
            i = body.nearest((x,y,z))
            n = body.normals[i]
            depth = sum((a-b)*c for a,b,c in zip((x,y,z),body.points[i],n))
            gap = .020 if slot=="Vest" else .009 if slot in ("Torso","Body","Legs") else .004
            if depth < gap:
                x,y,z = [a+(gap-depth)*c for a,c in zip((x,y,z),n)]
        return x,y,z
    for prim, points in zip(primitives,positions):
        attrs = prim["attributes"]
        fitted = [tailor(p) for p in points]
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
