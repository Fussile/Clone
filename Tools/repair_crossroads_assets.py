"""Repair generated packages named in the latest Survival log or selected log files.

Run via UnrealEditor -ExecutePythonScript. Optional arguments are paths to Unreal logs.
Backups go in Saved/WarningAssetBackup.
"""

from pathlib import Path
import re
import shutil
import sys

import unreal as u

root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
review = root / "Saved"
logs = [Path(path) for path in sys.argv[1:]] or [review / "Logs" / "Survival.log"]
warnings = "\n".join(path.read_text(encoding="utf-8", errors="replace") for path in logs)
usage_paths = sorted(set(re.findall(r"Material (/Game/\S+) missing usage flag Nanite", warnings)))
nanite_blends = (u.BlendMode.BLEND_OPAQUE, u.BlendMode.BLEND_MASKED)
invalid_slots = {}
for slot, name in re.findall(r"Invalid material \[([^\]]+)\] used on Nanite static mesh \[([^\]]+)\]", warnings):
    invalid_slots.setdefault(name, set()).add(slot)
pavement_paths = sorted(set(re.findall(r"found NaN in Bounds of '(/Game/[^']+)'", warnings)))
rocks = sorted(set(re.findall(r"Please resave (/Game/\S+?\.\w+)\.", warnings)))
assets = u.get_editor_subsystem(u.EditorAssetSubsystem)
meshes = u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
registry = u.AssetRegistryHelpers.get_asset_registry()
material_editor = u.MaterialEditingLibrary
if meshes is None:
    raise RuntimeError("Run this script with -ExecutePythonScript in Unreal Editor.")

def backup(asset):
    relative = Path(asset.get_path_name().split(".", 1)[0].removeprefix("/Game/")).with_suffix(".uasset")
    source = root / "Content" / relative
    target = review / "WarningAssetBackup" / relative
    if not target.exists():
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, target)

def save(asset):
    if not assets.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Cannot save {asset.get_path_name()}")
    u.log("WARNINGFIX saved " + asset.get_path_name())

def material_ref(material):
    blend = None
    while isinstance(material, u.MaterialInstance):
        overrides = material.get_editor_property("base_property_overrides")
        if blend is None and overrides.get_editor_property("override_blend_mode"):
            blend = overrides.get_editor_property("blend_mode")
        material = material.get_editor_property("parent")
    if isinstance(material, u.Material):
        return material, blend if blend is not None else material.get_editor_property("blend_mode")
    return None, blend

def local_gltf_parent(parent, base):
    if parent == base:
        return assets.load_asset("/Game/Art/Crossroads/Materials/M_GLTFNanite")
    assert isinstance(parent, u.MaterialInstanceConstant), parent.get_path_name()
    assert parent.get_path_name().startswith("/InterchangeAssets/gltf/"), parent.get_path_name()
    parent_path = "/Game/Art/Crossroads/Materials/GLTF/" + parent.get_name()
    if assets.does_asset_exist(parent_path):
        return assets.load_asset(parent_path)
    duplicate = assets.duplicate_asset(parent.get_path_name(), parent_path)
    assert duplicate, parent_path
    local_parent = local_gltf_parent(parent.get_editor_property("parent"), base)
    material_editor.set_material_instance_parent(duplicate, local_parent)
    save(duplicate)
    return duplicate


registry.wait_for_completion()
for data in registry.get_assets_by_class(u.TopLevelAssetPath("/Script/Engine", "StaticMesh")):
    name = str(data.asset_name)
    if name not in invalid_slots or not str(data.package_name).startswith("/Game/"):
        continue
    mesh = data.get_asset()
    settings = meshes.get_nanite_settings(mesh)
    if not settings.enabled:
        continue
    slots = mesh.get_editor_property("static_materials")
    matching = [s.material_interface for s in slots if s.material_interface and
                invalid_slots[name].intersection((str(s.material_slot_name), s.material_interface.get_name()))]
    if not matching:
        u.log_warning("WARNINGFIX missing matching material on " + mesh.get_path_name())
        continue
    if any(material_ref(m)[1] not in nanite_blends for m in matching):
        backup(mesh)
        settings.enabled = False
        meshes.set_nanite_settings(mesh, settings)
        save(mesh)

for path in usage_paths:
    asset = assets.load_asset(path)
    if not asset:
        u.log_warning("WARNINGFIX material path no longer present " + path)
        continue
    base, blend = material_ref(asset)
    if not base or blend not in nanite_blends:
        u.log_warning("WARNINGFIX non-opaque usage " + path)
        continue
    if base.get_path_name() == "/InterchangeAssets/gltf/M_Default.M_Default":
        local_path = "/Game/Art/Crossroads/Materials/M_GLTFNanite"
        local_base = assets.load_asset(local_path) if assets.does_asset_exist(local_path) else None
        if local_base is None:
            local_base = assets.duplicate_asset(base.get_path_name(), local_path)
            assert local_base, local_path
            local_base.set_editor_property("used_with_nanite", True)
            material_editor.recompile_material(local_base)
            save(local_base)
        assert local_base.get_editor_property("used_with_nanite")
        child = asset
        parent = child.get_editor_property("parent")
        while parent.get_path_name().startswith("/Game/"):
            child = parent
            parent = child.get_editor_property("parent")
        assert isinstance(child, u.MaterialInstanceConstant), child.get_path_name()
        backup(child)
        material_editor.set_material_instance_parent(child, local_gltf_parent(parent, base))
        assert material_ref(asset)[1] == blend, asset.get_path_name()
        save(child)
        continue
    if not base.get_path_name().startswith("/Game/"):
        raise RuntimeError("Unhandled shared material parent " + base.get_path_name())
    if not base.get_editor_property("used_with_nanite"):
        backup(base)
        base.set_editor_property("used_with_nanite", True)
        material_editor.recompile_material(base)
        save(base)

for path in pavement_paths:
    mesh = assets.load_asset(path)
    if not isinstance(mesh, u.StaticMesh):
        continue
    backup(mesh)
    if not u.CrossroadsWorldBake.rebuild_fast_built_mesh(mesh):
        raise RuntimeError(f"Cannot rebuild {path}")
    save(mesh)

for path in rocks:
    mesh = assets.load_asset(path)
    if not isinstance(mesh, u.StaticMesh):
        continue
    backup(mesh)
    save(mesh)

u.log("WARNINGFIX complete")
