"""Author a lens frame in donor coordinates before Interchange changes coordinate systems."""
import struct

# Center as a fraction of the isolated model bounds, clear radius as a fraction of width.
# The pack's open sights have a separate baked reticle card. Gameplay supplies that reticle.
WINDOWS = {
    "ReflexWindow": ((.499, .891, .710), .23),
    "RailReflex": ((.499, .912, .733), .22),
    "HoloWindow": ((.502, .933, .765), .20),
    "InfraredWindow": ((.585, .000, .454), .177),
    "VariableEyepiece": ((.503, .973, .539), .218),
}
OPEN = {"ReflexWindow", "RailReflex", "HoloWindow"}


def mark_window(name, doc, binary, primitives):
    center, radius = WINDOWS[name]
    positions = [doc["accessors"][p["attributes"]["POSITION"]] for p in primitives]
    low = [min(a["min"][i] for a in positions) for i in range(3)]
    span = [max(a["max"][i] for a in positions) - low[i] for i in range(3)]
    x, y, z = [low[i] + span[i] * center[i] for i in range(3)]
    r = span[0] * radius
    if name in OPEN:
        primitives[:] = [p for p in primitives if doc["materials"][p["material"]]["name"].lower() != "material"]
    # A masked guide triangle survives axis conversion, import scale and handedness.
    # The right-angle vertex is the center, its short leg points forward and its long leg up.
    forward = -1 if name == "VariableEyepiece" else 1
    pts = [(x, y, z), (x, y + forward*r*.35, z), (x, y, z+r)]
    binary.extend(bytes(-len(binary) % 4))
    view = len(doc["bufferViews"])
    doc["bufferViews"].append(dict(buffer=0, byteOffset=len(binary), byteLength=36, target=34962))
    binary.extend(b"".join(struct.pack("<3f", *p) for p in pts))
    accessor = len(doc["accessors"])
    doc["accessors"].append(dict(bufferView=view, componentType=5126, count=3, type="VEC3",
                                 min=list(map(min,zip(*pts))), max=list(map(max,zip(*pts)))))
    material = len(doc["materials"])
    doc["materials"].append(dict(name="OpticFrame", alphaMode="MASK", doubleSided=True,
                                 pbrMetallicRoughness=dict(baseColorFactor=[0,0,0,0])))
    primitives.append(dict(attributes={"POSITION":accessor}, material=material, mode=4))
