"""Import wearable meshes into their own packages for editor play and cooking."""
from pathlib import Path
import hashlib
import re
import runpy
import unreal


def prepare():
    root = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    tools = root / "Tools"
    glb = runpy.run_path(str(tools / "prepare_sidearm_glb.py"))
    recipe = tools / "fit_survivor_gear.py"
    fit = runpy.run_path(str(recipe))
    rig = root / "SourceArt/Crossroads/Survivor/SK_Survivor.glb"
    catalogue = (root / "Source/Survival/Private/SurvivalGear.h").read_text(encoding="utf-8")
    slots = dict(re.findall(r'\{TEXT\("([^"]+)"\), TEXT\("[^"]+"\), TEXT\("([^"]+)"\)', catalogue))
    rig_hash = hashlib.sha256(recipe.read_bytes()+rig.read_bytes()).hexdigest()
    survivor = None
    for source in sorted((root / "SourceArt" / "Equipment").glob("SM_*.glb")):
        folder = "/Game/Art/Equipment/" + source.stem.removeprefix("SM_")
        path = folder + "/" + source.stem
        current = assets.load_asset(path) if assets.does_asset_exist(path) else None
        digest = hashlib.sha256(source.read_bytes()).hexdigest()
        item = source.stem.removeprefix("SM_")
        pieces = fit["OUTFIT_PARTS"].get(item, [])
        if any(piece == "Legs" for piece, _ in pieces):
            targets = [(item + "_top", "Torso"), (item + "_trousers", "Legs")]
        else:
            targets = [(item, slots[item])]
        for mesh_id, slot in targets:
            fitted_name = "SK_" + mesh_id
            fitted_folder = f"/Game/Art/Equipment/{mesh_id}/Tailored"
            fitted_path = fitted_folder + "/" + fitted_name
            worn = assets.load_asset(fitted_path) if assets.does_asset_exist(fitted_path) else None
            revision = digest + rig_hash + slot
            if not worn or assets.get_metadata_tag(worn, "SurvivorFit") != revision:
                if survivor is None:
                    survivor = fit["Survivor"](*glb["read_glb"](rig))
                model, binary = glb["read_glb"](source)
                fit["fit"](survivor, model, binary, slot, item)
                generated = root / "Saved/GeneratedArt/Wearables" / (fitted_name + ".glb")
                glb["write_glb"](generated, model, binary)
                task = unreal.AssetImportTask()
                task.filename = str(generated)
                task.destination_path = fitted_folder
                task.destination_name = fitted_name
                task.automated = task.replace_existing = task.save = True
                unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
                worn = next(obj for obj in task.get_objects() if isinstance(obj, unreal.SkeletalMesh))
                if worn.get_path_name().split(".")[0] != fitted_path and not assets.rename_loaded_asset(worn, fitted_path):
                    raise RuntimeError(f"Could not name fitted garment {item}")
                assets.set_metadata_tag(worn, "SurvivorFit", revision)
                if not assets.save_loaded_asset(worn, only_if_is_dirty=False):
                    raise RuntimeError(f"Could not save fitted garment {item}")
        if current and assets.get_metadata_tag(current, "GearSource") == digest:
            continue
        task = unreal.AssetImportTask()
        task.filename = str(source)
        task.destination_path = folder
        task.destination_name = source.stem
        task.automated = True
        task.replace_existing = True
        task.save = True
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        meshes = [obj for obj in task.get_objects() if isinstance(obj, unreal.StaticMesh)]
        if len(meshes) != 1:
            raise RuntimeError(f"Expected one wearable mesh from {source.name}")
        mesh = meshes[0]
        if mesh.get_path_name().split(".")[0] != path and not assets.rename_loaded_asset(mesh, path):
            raise RuntimeError(f"Could not name {source.name}")
        assets.set_metadata_tag(mesh, "GearSource", digest)
        if not assets.save_loaded_asset(mesh, only_if_is_dirty=False):
            raise RuntimeError(f"Could not save {path}")
