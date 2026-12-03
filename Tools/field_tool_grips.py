"""Fit the existing survivor gloves and forearms to the handles of each field tool."""
from pathlib import Path
import runpy

TOOLS = Path(__file__).parent


def prepare(source, output, names):
    sections = runpy.run_path(str(TOOLS / "field_hands.py"))["held_sections"](source)
    append = runpy.run_path(str(TOOLS / "player_viewmodel_arms.py"))["append_sections"]
    glb = runpy.run_path(str(TOOLS / "prepare_sidearm_glb.py"))
    centers = {side: [sum(axis)/len(axis) for axis in zip(*attrs["POSITION"])]
               for side, part, _, attrs, _ in sections if part == "ViewmodelGloves"}
    for name in names:
        model, binary = glb["read_glb"](source / "FieldTools" / (name + ".glb"))
        parts = []
        for side, part, texture, attrs, indices in sections:
            if name == "Hatchet" and side == "L":
                continue
            # glTF is Y-up. The saw's front bail runs across its housing.
            if name == "Chainsaw":
                target = (0, .152, -.102) if side == "L" else (0, .042, .10)
            else:
                target = (0, .17 if side == "L" else -.044, 0)
            fitted = {"TEXCOORD_0": attrs["TEXCOORD_0"]}
            for key in ("NORMAL", "POSITION"):
                rows = []
                for row in attrs[key]:
                    x, y, z = [v-c for v,c in zip(row, centers[side])] if key == "POSITION" else row
                    if name == "Chainsaw" and side == "L":
                        x, y = y, -x
                    rows.append((x+target[0],y+target[1],z+target[2]) if key == "POSITION" else (x,y,z))
                fitted[key] = rows
            parts.append((part,texture,fitted,indices))
        append(model,binary,model["meshes"][0],parts,name)
        binary.extend(bytes(-len(binary)%4))
        glb["write_glb"](output / name / "Held.glb",model,binary)
