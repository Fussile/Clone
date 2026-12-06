"""Restore the arm scale and animation pivots of the two mixed-unit FPS bakes."""

import math
import struct


# Source receiver pivot in each baked frame, its intended center in meters,
# and the arm-to-weapon unit conversion measured on the source rig.
FITS = {
    "DesertEagle": ((-.363257807, -1.60823818, 0.), (.197, -.007, .009), 10074.074,
                    (-1., -1., 1.)),
    "PumpShotgun": ((.24035787, -.76055194, -.06013268), (.377, -.048, -.031), 100.196,
                    (1., 1., 1.)),
}
RECEIVERS = {"DesertEagle": "Weapon_0726", "PumpShotgun": "Base_060"}


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def scale(v, factor):
    return tuple(x * factor for x in v)


def limit(v, length):
    return scale(v, min(1., length / max(math.hypot(*v), 1e-12)))


def conjugate(q):
    return (-q[0], -q[1], -q[2], q[3])


def multiply(a, b):
    x, y, z, w = a
    i, j, k, l = b
    return (w*i + x*l + y*k - z*j, w*j - x*k + y*l + z*i,
            w*k + x*j - y*i + z*l, w*l - x*i - y*j - z*k)


def rotate(q, v):
    return multiply(multiply(q, (*v, 0.)), conjugate(q))[:3]


def read_floats(model, data, index):
    accessor = model["accessors"][index]
    view = model["bufferViews"][accessor["bufferView"]]
    width = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[accessor["type"]]
    assert accessor["componentType"] == 5126
    start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    return [struct.unpack_from("<" + "f" * width, data, start + i * view.get("byteStride", 4 * width))
            for i in range(accessor["count"])]


def append_floats(model, data, rows, kind):
    data.extend(bytes(-len(data) % 4))
    views = model["bufferViews"]
    raw = struct.pack("<" + "f" * (len(rows) * len(rows[0])), *(x for row in rows for x in row))
    views.append({"buffer": 0, "byteOffset": len(data), "byteLength": len(raw)})
    data.extend(raw)
    accessors = model["accessors"]
    bounds = list(zip(*rows))
    accessors.append({"bufferView": len(views) - 1, "componentType": 5126, "count": len(rows),
                      "type": kind, "min": [min(axis) for axis in bounds], "max": [max(axis) for axis in bounds]})
    return len(accessors) - 1


def fit(name, model, data):
    old_center, center, arm_scale, signs = FITS[name]
    receiver = next(i for i, node in enumerate(model["nodes"]) if node.get("name") == RECEIVERS[name])

    def orient(v):
        return tuple(s * x for s, x in zip(signs, v))

    def normalized(q):
        return scale(q, 1. / math.hypot(*q))

    def motion(clip, tracks, node, path, count, default):
        sampler = tracks.get((node, path))
        if sampler is None:
            return [default] * count
        values = read_floats(model, data, clip["samplers"][sampler]["output"])
        if len(values) == count:
            return values
        assert len(values) == 2 and values[0] == values[-1], (name, clip["name"], node, path)
        return [values[0]] * count

    meshes = model["meshes"][0]["primitives"]
    for primitive in meshes:
        label = model["materials"][primitive["material"]]["name"]
        if label.startswith("GunPart"):
            continue
        attrs = primitive["attributes"]
        positions = [add(center, scale(orient(sub(p, old_center)), arm_scale))
                     for p in read_floats(model, data, attrs["POSITION"])]
        attrs["POSITION"] = append_floats(model, data, positions, "VEC3")
        normals = [orient(v) for v in read_floats(model, data, attrs["NORMAL"])]
        attrs["NORMAL"] = append_floats(model, data, normals, "VEC3")

    for clip in model["animations"]:
        # The service bake flattens the animated joints into siblings and uses
        # one timeline per action. Constant channels have two identical keys.
        tracks = {(ch["target"]["node"], ch["target"]["path"]): ch["sampler"] for ch in clip["channels"]}
        source = max((s["input"] for s in clip["samplers"]), key=lambda i: model["accessors"][i]["count"])
        count = model["accessors"][source]["count"]
        rotations = [normalized(q) for q in motion(clip, tracks, receiver, "rotation", count, (0., 0., 0., 1.))]
        translations = motion(clip, tracks, receiver, "translation", count, (0., 0., 0.))
        travel_limit = .045 if clip["name"] == "GameReload" else .022
        root_motion = []
        for q, t in zip(rotations, translations):
            if q[3] < 0:
                q = scale(q, -1.)
            # Limit rotation around the corrected pivot while keeping authored
            # hand and action movement relative to the receiver.
            swing = limit(orient(q[:3]), math.sin(math.radians(8)))
            bounded = (*swing, math.sqrt(1. - sum(x*x for x in swing)))
            displacement = sub(add(rotate(q, old_center), t), old_center)
            offset = limit(scale(orient(displacement), arm_scale), travel_limit)
            root_motion.append((bounded, add(center, offset), conjugate(q)))

        for node in sorted(i for i, path in tracks if path == "rotation"):
            translations_at_joint = motion(clip, tracks, node, "translation", count, (0., 0., 0.))
            rotations_at_joint = motion(clip, tracks, node, "rotation", count, (0., 0., 0., 1.))
            rotation_out, translation_out = [], []
            joint = model["nodes"][node]["name"]
            arm_joint = not joint.startswith(("Weapon_", "Charging_Handle_", "Hammer_", "Mag_Bullet_",
                                              "Magazine_", "Base_", "Pump_", "Shell_"))
            support = ".L_" in joint or ".L." in joint
            # Preserve the firing grip. Only the support arm makes the larger
            # independent gesture in the reload take.
            arm_motion = .48 if clip["name"] == "GameReload" and support else .10
            for q, t, base_t, (bounded, pivot, inverse) in zip(
                    rotations_at_joint, translations_at_joint, translations, root_motion):
                delta_rotation = multiply(inverse, normalized(q))
                delta_offset = sub(add(rotate(delta_rotation, old_center), rotate(inverse, sub(t, base_t))),
                                   old_center)
                local = (*orient(delta_rotation[:3]), delta_rotation[3])
                local_offset = limit(scale(orient(delta_offset), arm_scale), .28 if arm_joint else .18)
                if arm_joint:
                    if local[3] < 0.:
                        local = scale(local, -1.)
                    local = normalized((*scale(local[:3], arm_motion), 1. + (local[3] - 1.) * arm_motion))
                    local_offset = scale(local_offset, arm_motion)
                turn = multiply(bounded, local)
                if rotation_out and sum(a*b for a, b in zip(rotation_out[-1], turn)) < 0:
                    turn = scale(turn, -1.)
                rotation_out.append(turn)
                translation_out.append(sub(add(pivot, rotate(bounded, local_offset)), rotate(turn, center)))

            for path, values, kind in (("rotation", rotation_out, "VEC4"), ("translation", translation_out, "VEC3")):
                sampler = clip["samplers"][tracks[node, path]]
                sampler["input"] = source
                sampler["output"] = append_floats(model, data, values, kind)
