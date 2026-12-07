"""Fit first-person service weapon rigs in the coordinate frame of the visible mesh."""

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


# Center of the rear notch, tip of the front post and local up in the
# flattened GLB bind pose (meters). GunRear/GunFront still measure model length.
IRON_SIGHTS = {
    "Python357": ((.11396, .02174, .00121), (.29347, -.02562, -.01036), (.27143, .96229, -.01795)),
    "PumpShotgun": ((.42359, .05096, .00216), (1.00586, .03914, .00683), (0., 1., 0.)),
    "DesertEagle": ((.04295, .02614, 0.), (.25685, .02626, 0.), (0., 1., 0.)),
}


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


def prepare_held(name, model, data, add_sight):
    if name in FITS:
        fit(name, model, data)
    rear, front, up = IRON_SIGHTS[name]
    receiver = RECEIVERS.get(name, "R48_J0")
    parent = next(i for i, node in enumerate(model["nodes"]) if node["name"] == receiver)
    for marker, point in (("RearSight", rear), ("FrontSight", front), ("SightUp", add(rear, scale(up, .02)))):
        add_sight(model, data, parent, marker, point)


def eagle_receiver(action, time, duration):
    # Move the receiver about the firing grip. The donor's world translation
    # switches origins between takes and cannot supply camera-space motion.
    phase = time / duration
    pitch = 0.
    offset = (0., 0., 0.)
    if action == "GameFire":
        kick = math.sin(math.pi * min(phase / .38, 1.)) ** 2
        pitch = math.radians(6.) * kick
        offset = (-.015 * kick, 0., 0.)
    elif action == "GameWalk":
        offset = (0., .003 * math.sin(2. * math.pi * phase), 0.)
    elif action == "GameReload":
        dip = math.sin(math.pi * phase) ** 2
        pitch = math.radians(-6.) * dip
        offset = (-.012 * dip, -.018 * dip, 0.)
    return (0., 0., math.sin(pitch / 2.), math.cos(pitch / 2.)), offset


def smooth_reload_arm(values):
    weights = (1, 2, 3, 4, 5, 4, 3, 2, 1)
    padded = [values[0]] * 4 + values + [values[-1]] * 4
    result = [values[0]]
    for i in range(1, len(values) - 1):
        window = padded[i:i + len(weights)]
        result.append(tuple(sum(w * x for w, x in zip(weights, axis)) / 25. for axis in zip(*window)))
    return result + [values[-1]]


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
        times = [row[0] for row in read_floats(model, data, source)]
        for q, t, time in zip(rotations, translations, times):
            if q[3] < 0:
                q = scale(q, -1.)
            # Limit rotation around the corrected pivot while keeping authored
            # hand and action movement relative to the receiver.
            swing = limit(orient(q[:3]), math.sin(math.radians(8)))
            bounded = (*swing, math.sqrt(1. - sum(x*x for x in swing)))
            displacement = sub(add(rotate(q, old_center), t), old_center)
            offset = limit(scale(orient(displacement), arm_scale), travel_limit)
            pivot = add(center, offset)
            weight = 1.
            if name == "DesertEagle":
                bounded, offset = eagle_receiver(clip["name"], time, times[-1])
                grip = (.060, -.060, 0.)
                pivot = add(add(grip, offset), rotate(bounded, sub(center, grip)))
                # Idle and walk hold a single grip. Ease the articulated action
                # back to that same grip before the game switches clips.
                weight = 0.
                if clip["name"] in ("GameFire", "GameReload"):
                    fade_in, fade_out = (.18, .32) if clip["name"] == "GameReload" else (.065, .12)
                    edge = min(1., time / fade_in, (times[-1] - time) / fade_out)
                    weight = edge * edge * (3. - 2. * edge)
            elif clip["name"] == "GameWalk":
                # The shotgun's walk bob was authored in meters after retargeting.
                pivot = add(center, displacement)
            root_motion.append((bounded, pivot, conjugate(q), weight))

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
            for q, t, base_t, (bounded, pivot, inverse, weight) in zip(
                    rotations_at_joint, translations_at_joint, translations, root_motion):
                delta_rotation = multiply(inverse, normalized(q))
                delta_offset = sub(add(rotate(delta_rotation, old_center), rotate(inverse, sub(t, base_t))),
                                   old_center)
                local = (*orient(delta_rotation[:3]), delta_rotation[3])
                local_offset = limit(scale(orient(delta_offset), arm_scale), .28 if arm_joint else .18)
                influence = weight * (arm_motion if arm_joint else 1.)
                if name == "DesertEagle" and arm_joint:
                    # The support wrist crosses 180 degrees during reload. Use
                    # the continuous signed sine of the turn for the partial
                    # gesture so neighboring frames cannot flip the elbow.
                    local = normalized((*scale(local[:3], local[3] * influence), 1.))
                    local_offset = scale(local_offset, influence)
                elif influence < 1.:
                    if local[3] < 0.:
                        local = scale(local, -1.)
                    local = normalized((*scale(local[:3], influence), 1. + (local[3] - 1.) * influence))
                    local_offset = scale(local_offset, influence)
                turn = multiply(bounded, local)
                if rotation_out and sum(a*b for a, b in zip(rotation_out[-1], turn)) < 0:
                    turn = scale(turn, -1.)
                rotation_out.append(turn)
                translation_out.append(sub(add(pivot, rotate(bounded, local_offset)), rotate(turn, center)))

            if name == "DesertEagle" and clip["name"] == "GameReload" and arm_joint:
                # A cut in the source reload jumps the support fingers between
                # poses in one key. Filter the arm tracks together at the 30 Hz
                # bake rate, preserving the shared ready pose at either end.
                rotation_out = [normalized(q) for q in smooth_reload_arm(rotation_out)]
                translation_out = smooth_reload_arm(translation_out)

            for path, values, kind in (("rotation", rotation_out, "VEC4"), ("translation", translation_out, "VEC3")):
                sampler = clip["samplers"][tracks[node, path]]
                sampler["input"] = source
                sampler["output"] = append_floats(model, data, values, kind)


def survivor_hands(model, data, donor, donor_data, fits, skin, read, append_sections):
    # The Python already wears the survivor's bare arm and fingernail meshes.
    # Rebind those vertices in the target grip, discarding all donor clothing.
    mesh = model["meshes"][0]
    mesh["primitives"] = [p for p in mesh["primitives"]
                          if model["materials"][p["material"]]["name"].startswith("GunPart")]
    sections = []
    for p in donor["meshes"][0]["primitives"]:
        material = donor["materials"][p["material"]]
        name = material["name"]
        if not name.startswith("Viewmodel"):
            continue
        attrs = {k:read(donor, donor_data, idx, {"POSITION":3,"NORMAL":3,"TEXCOORD_0":2,"JOINTS_0":4,"WEIGHTS_0":4}[k])
                 for k,idx in p["attributes"].items()}
        for i,(pos,normal,js,ws) in enumerate(zip(attrs["POSITION"],attrs["NORMAL"],attrs["JOINTS_0"],attrs["WEIGHTS_0"])):
            xyz = [0.,0.,0.]
            direction = [0.,0.,0.]
            weights = {}
            for joint,weight in zip(js,ws):
                if weight <= 0.: continue
                target, affine = fits[joint]
                weights[target] = weights.get(target,0.)+weight
                for axis,row in enumerate(affine):
                    xyz[axis] += weight*(sum(a*b for a,b in zip(row,pos))+row[3])
                    direction[axis] += weight*sum(a*b for a,b in zip(row,normal))
            attrs["POSITION"][i] = xyz
            attrs["NORMAL"][i] = scale(direction,1./max(1.e-9,math.hypot(*direction)))
            attrs["JOINTS_0"][i] = list(weights)+[0]*(4-len(weights))
            attrs["WEIGHTS_0"][i] = list(weights.values())+[0.]*(4-len(weights))
        nails = material["pbrMetallicRoughness"]["baseColorTexture"]["index"] == 1
        sections.append(("ViewmodelGlovesNails" if nails else name, skin/("Std_Nails.jpg" if nails else "Std_Skin_Arm.jpg"),
                         attrs, [i for i, in read(donor,donor_data,p["indices"],1)]))
    append_sections(model,data,mesh,sections,"Service")


def python_actions(model, data):
    import copy
    nodes = {n["name"]:i for i,n in enumerate(model["nodes"])}
    fire = next(c for c in model["animations"] if c["name"]=="GameFire")
    receiver = {ch["target"]["path"]:ch["sampler"] for ch in fire["channels"] if ch["target"]["node"]==nodes["R48_J0"]}
    for ch in fire["channels"]:
        if ch["target"]["node"] in (nodes["R48_J2"],nodes["R48_J9"]):
            ch["sampler"] = receiver[ch["target"]["path"]]

    # Each cut follows a completed insertion in the source take. Blend into
    # the same close-cylinder gesture after the last requested cartridge.
    full = next(c for c in model["animations"] if c["name"]=="GameReload")
    source = max((s["input"] for s in full["samplers"]),key=lambda i:model["accessors"][i]["count"])
    times = [t for t, in read_floats(model,data,source)]
    close = min(range(len(times)), key=lambda i:abs(times[i]-6.12))
    for count,cut in enumerate((1.73,2.57,3.42,4.27,5.13),1):
        end = min(range(len(times)),key=lambda i:abs(times[i]-cut))
        indexes = [*range(end+1), *range(close,len(times))]
        blend_keys = 4
        timeline = [*times[:end+1], *(times[end]+i/30 for i in range(1,blend_keys+1)),
                    *(times[end]+(blend_keys+1)/30+t-times[close] for t in times[close:])]
        ti = append_floats(model,data,[(t,) for t in timeline],"SCALAR")
        clip=copy.deepcopy(full)
        clip["name"]="Insert"+str(count)
        for sampler in clip["samplers"]:
            values=read_floats(model,data,sampler["output"])
            if len(values)==2 and values[0]==values[-1]:
                sampler["input"]=append_floats(model,data,[(0.,),(timeline[-1],)],"SCALAR")
                continue
            if sampler["input"]!=source and read_floats(model,data,sampler["input"])!=[(t,) for t in times]:
                raise ValueError("Unexpected Python reload timeline")
            kept=[values[i] for i in indexes]
            qa,qb=values[end],values[close]
            quaternion=len(qa)==4
            if quaternion and sum(x*y for x,y in zip(qa,qb))<0:
                kept[end+1:]=[scale(q,-1.) for q in kept[end+1:]]
                qb=kept[end+1]
            blend=[]
            for i in range(1,blend_keys+1):
                t=i/(blend_keys+1)
                v=tuple(a+(b-a)*t for a,b in zip(qa,qb))
                blend.append(scale(v,1./math.hypot(*v)) if quaternion else v)
            kept[end+1:end+1]=blend
            sampler["input"]=ti
            sampler["output"]=append_floats(model,data,kept,"VEC4" if quaternion else "VEC3")
        model["animations"].append(clip)
