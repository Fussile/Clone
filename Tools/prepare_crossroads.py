"""Import the starter art and prepare the editable playtest map in UE5.8."""

import hashlib
import lzma
import os
from pathlib import Path
import re
import runpy
import traceback

import unreal


TOOLS = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())) / "Tools"
SOURCE = TOOLS.parent / "SourceArt" / "Crossroads"
ART = "/Game/Art/Crossroads"
SURFACES = ART + "/Surfaces"
PLAYER = ART + "/Player"
BUILDING = ART + "/Building"
ZOMBIE = ART + "/StationZombie"
WEAPON_AUDIO = "/Game/Audio/Weapons"
VIEWMODEL = ART + "/DressedSidearm"
RIFLE_VIEWMODEL = ART + "/DressedSniper"
LEVEL = "/Game/Maps/L_SouthernCrossroads"


def import_asset(source, directory, asset_type, options=None, *, replace_existing=False,
                 refresh_if_source_changed=False):
    name = source.stem
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    path = f"{directory}/{name}"
    asset = assets.load_asset(path) if assets.does_asset_exist(path) else None
    revision = None
    if refresh_if_source_changed:
        revision = hashlib.sha256(source.read_bytes()).hexdigest()
        replace_existing |= asset is not None and assets.get_metadata_tag(asset, "CrossroadsSourceHash") != revision
    if asset is None or replace_existing:
        if not source.is_file():
            raise FileNotFoundError(source)
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(source))
        task.set_editor_property("destination_path", directory)
        task.set_editor_property("destination_name", name)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", replace_existing)
        if options is not None:
            task.set_editor_property("options", options)
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        matching = [item for item in task.get_objects() if isinstance(item, asset_type)]
        if not matching and source.suffix == ".usda":
            matching = [asset for path in assets.list_assets(directory, recursive=True)
                        if isinstance((asset := assets.load_asset(path)), asset_type)]
        if len(matching) != 1:
            raise RuntimeError(f"Expected one {asset_type.__name__} from {source}.")
        asset = matching[0]
        if asset.get_path_name().split(".")[0] != path:
            if not assets.rename_loaded_asset(asset, path):
                raise RuntimeError(f"Could not save {source} as {path}.")
        if revision is not None:
            assets.set_metadata_tag(asset, "CrossroadsSourceHash", revision)
        if not assets.save_directory(directory, only_if_is_dirty=True, recursive=True):
            raise RuntimeError(f"Could not save imported assets in {directory}.")
    if not isinstance(asset, asset_type):
        raise RuntimeError(f"{path} has an unexpected asset type.")
    return asset


def make_material(directory, name, textures, tint=None, world_repeat_cm=None, *, scalars=()):
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    path = f"{directory}/{name}"
    editing = unreal.MaterialEditingLibrary
    world_material = directory == ART + "/World" or directory.startswith(ART + "/World/")
    projection_version = "2" if any(prop == unreal.MaterialProperty.MP_NORMAL for _,_,_,prop in textures) else "1"
    if assets.does_asset_exist(path):
        material = assets.load_asset(path)
        # A failed projection can leave a saved asset with a partial graph.
        if world_repeat_cm is None or assets.get_metadata_tag(material, "CrossroadsProjection") == projection_version:
            if world_material and not material.get_editor_property("used_with_nanite"):
                material.set_editor_property("used_with_nanite", True)
                editing.recompile_material(material)
                if not assets.save_loaded_asset(material):
                    raise RuntimeError(f"Could not save Nanite usage for {path}.")
            return material
        editing.delete_all_material_expressions(material)
    else:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        material = tools.create_asset(name, directory, unreal.Material, unreal.MaterialFactoryNew())
        if material is None:
            raise RuntimeError(f"Could not create {path}.")
    if world_material:
        material.set_editor_property("used_with_nanite", True)
    uv = None
    if world_repeat_cm is not None:
        # Pick a projection on each flat face so a 40 m wall and a 1 m jamb
        # use the same physical texel density, including rotated structures.
        pos = editing.create_material_expression(material, unreal.MaterialExpressionWorldPosition, -900, 0)
        uv = editing.create_material_expression(material, unreal.MaterialExpressionCustom, -620, 0)
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", unreal.Name("P"))
        uv.set_editor_property("inputs", [pin])
        uv.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT2)
        uv.set_editor_property("code", (
            "float3 n = abs(cross(ddx(P.xyz),ddy(P.xyz))); "
            "float2 uv = n.z >= max(n.x,n.y) ? P.xy : "
            "(n.x > n.y ? float2(P.y,-P.z) : float2(P.x,-P.z)); "
            f"return uv / {world_repeat_cm:.1f};"
        ))
        if not editing.connect_material_expressions(pos, "", uv, "P"):
            raise RuntimeError(f"Could not project textures for {path}.")
    if not textures and tint is not None:
        color = editing.create_material_expression(material, unreal.MaterialExpressionConstant3Vector, -300, 0)
        color.set_editor_property("constant", tint)
        if not editing.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR):
            raise RuntimeError(f"Could not color {path}.")
    for index, (texture, sampler, output, prop) in enumerate(textures):
        sample = editing.create_material_expression(
            material, unreal.MaterialExpressionTextureSample, -320, index * 240
        )
        sample.set_editor_property("texture", texture)
        sample.set_editor_property("sampler_type", sampler)
        if uv and not editing.connect_material_expressions(uv, "", sample, "UVs"):
            raise RuntimeError(f"Could not set texture scale for {path}.")
        expression = sample
        if tint is not None and prop == unreal.MaterialProperty.MP_BASE_COLOR:
            color = editing.create_material_expression(
                material, unreal.MaterialExpressionConstant3Vector, -320, 180
            )
            color.set_editor_property("constant", tint)
            expression = editing.create_material_expression(
                material, unreal.MaterialExpressionMultiply, -125, 0
            )
            if (not editing.connect_material_expressions(sample, output, expression, "A")
                    or not editing.connect_material_expressions(color, "", expression, "B")):
                raise RuntimeError(f"Could not tint {path}.")
            output = ""
        if not editing.connect_material_property(expression, output, prop):
            raise RuntimeError(f"Could not connect {texture.get_name()} to {path}.")
    for index, (value, target) in enumerate(scalars):
        constant = editing.create_material_expression(
            material, unreal.MaterialExpressionConstant, -320, (len(textures) + index) * 240
        )
        constant.set_editor_property("r", value)
        if not editing.connect_material_property(constant, "", target):
            raise RuntimeError(f"Could not set {target} for {path}.")
    editing.recompile_material(material)
    if world_repeat_cm is not None:
        assets.set_metadata_tag(material, "CrossroadsProjection", projection_version)
    if not assets.save_loaded_asset(material):
        raise RuntimeError(f"Could not save {path}.")
    return material


def import_surfaces():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    sampler = unreal.MaterialSamplerType
    prop = unreal.MaterialProperty
    for role in ("Ground036", "Asphalt021", "Concrete034"):
        source = SOURCE / "ambientCG" / role
        color = import_asset(source / f"{role}_Color.jpg", SURFACES, unreal.Texture2D)
        normal = import_asset(source / f"{role}_NormalDX.jpg", SURFACES, unreal.Texture2D)
        roughness = import_asset(source / f"{role}_Roughness.jpg", SURFACES, unreal.Texture2D)
        normal.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        normal.set_editor_property("srgb", False)
        roughness.set_editor_property("srgb", False)
        if not assets.save_loaded_asset(normal) or not assets.save_loaded_asset(roughness):
            raise RuntimeError(f"Could not save texture settings for {role}.")
        make_material(SURFACES, f"M_{role}", (
            (color, sampler.SAMPLERTYPE_COLOR, "RGB", prop.MP_BASE_COLOR),
            (normal, sampler.SAMPLERTYPE_NORMAL, "RGB", prop.MP_NORMAL),
            (roughness, sampler.SAMPLERTYPE_LINEAR_COLOR, "R", prop.MP_ROUGHNESS),
        ))


def import_building():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    editing = unreal.MaterialEditingLibrary
    prop = unreal.MaterialProperty

    timber_path = TOOLS.parent / "Saved" / "GeneratedArt" / "T_TimberPlanks.png"
    if not assets.does_asset_exist(f"{BUILDING}/{timber_path.stem}"):
        generate = runpy.run_path(str(TOOLS / "build_timber_texture.py"))
        generate["write_timber_texture"](timber_path)
    texture = import_asset(timber_path, BUILDING, unreal.Texture2D)
    timber = make_material(BUILDING, "M_CrossroadsTimber", (
        (texture, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "RGB", prop.MP_BASE_COLOR),
    ))
    stone = assets.load_asset(f"{SURFACES}/M_Concrete034")

    ghost_path = f"{BUILDING}/M_BuildPlan"
    ghost = assets.load_asset(ghost_path) if assets.does_asset_exist(ghost_path) else None
    if ghost is None:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        ghost = tools.create_asset("M_BuildPlan", BUILDING, unreal.Material, unreal.MaterialFactoryNew())
        if ghost is None:
            raise RuntimeError(f"Could not create {ghost_path}.")
        ghost.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        ghost.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        color = editing.create_material_expression(ghost, unreal.MaterialExpressionConstant3Vector, -300, 0)
        color.set_editor_property("constant", unreal.LinearColor(0.04, 0.65, 1.0, 1.0))
        opacity = editing.create_material_expression(ghost, unreal.MaterialExpressionConstant, -300, 180)
        opacity.set_editor_property("r", 0.32)
        if (not editing.connect_material_property(color, "", prop.MP_EMISSIVE_COLOR)
                or not editing.connect_material_property(opacity, "", prop.MP_OPACITY)):
            raise RuntimeError(f"Could not wire {ghost_path}.")
        editing.recompile_material(ghost)

    for material in (timber, stone, ghost):
        if not isinstance(material, unreal.Material):
            raise RuntimeError("A required construction material could not be loaded.")
        if not material.get_editor_property("used_with_instanced_static_meshes"):
            material.set_editor_property("used_with_instanced_static_meshes", True)
            editing.recompile_material(material)
        if not assets.save_loaded_asset(material):
            raise RuntimeError(f"Could not save {material.get_path_name()}.")

    path = f"{BUILDING}/M_DefenseSteel"
    if not assets.does_asset_exist(path):
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        steel = tools.create_asset("M_DefenseSteel", BUILDING, unreal.Material, unreal.MaterialFactoryNew())
        if steel is None:
            raise RuntimeError(f"Could not create {path}.")
        color = editing.create_material_expression(steel, unreal.MaterialExpressionConstant3Vector, -300, 0)
        color.set_editor_property("constant", unreal.LinearColor(0.075, 0.10, 0.12, 1.0))
        if not editing.connect_material_property(color, "", prop.MP_BASE_COLOR):
            raise RuntimeError(f"Could not wire {path}.")
        editing.recompile_material(steel)
        if not assets.save_loaded_asset(steel):
            raise RuntimeError(f"Could not save {path}.")


def import_inventory_icons():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    directory = ART + "/Inventory"
    generate = runpy.run_path(str(TOOLS / "build_item_icons.py"))["write_item_icons"]
    for source in generate(TOOLS.parent / "Saved" / "GeneratedArt" / "Inventory"):
        texture = import_asset(source, directory, unreal.Texture2D)
        texture.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        if not assets.save_loaded_asset(texture):
            raise RuntimeError(f"Could not save {texture.get_path_name()}.")


def import_local_medicine_sheet():
    sheet = TOOLS.parent / "SourceArt" / "Local" / "MedicineSheet.png"
    if sheet.is_file():
        texture = import_asset(sheet, ART + "/Local", unreal.Texture2D, replace_existing=True)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
        if not assets.save_loaded_asset(texture):
            raise RuntimeError("Could not save the local medicine icons.")


def import_skeletal_pack(directory, names, source, prepared=None, generator=None, *generator_inputs):
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if all(assets.does_asset_exist(f"{directory}/{name}") for name in names):
        return

    # Interchange can publish a single glTF clip as <source>_Anim in a nested folder.
    def recover_single_clip():
        mesh_path = f"{directory}/{names[0]}"
        if len(names) != 2 or not assets.does_asset_exist(mesh_path):
            return False
        skeleton = assets.load_asset(mesh_path).get_editor_property("skeleton")
        clips = []
        for asset_path in assets.list_assets(directory, recursive=True):
            item = assets.load_asset(asset_path)
            if isinstance(item, unreal.AnimSequence) and item.get_editor_property("skeleton") == skeleton:
                clips.append(item)
        return len(clips) == 1 and assets.rename_loaded_asset(clips[0], f"{directory}/{names[1]}")

    if recover_single_clip():
        if not assets.save_directory(directory, only_if_is_dirty=True):
            raise RuntimeError(f"Could not save {directory}.")
        return

    if generator is not None:
        runpy.run_path(str(TOOLS / f"{generator}.py"))[generator](source, prepared, *generator_inputs)
        source = prepared
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source))
    task.set_editor_property("destination_path", directory)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = task.get_objects()

    for name in names:
        path = f"{directory}/{name}"
        if assets.does_asset_exist(path):
            continue
        if name == names[0]:
            matching = [item for item in imported if isinstance(item, unreal.SkeletalMesh)]
        else:
            matching = [item for item in imported
                        if isinstance(item, unreal.AnimSequence) and re.search(rf"{re.escape(name)}(?:$|_)", item.get_name(), re.IGNORECASE)]
        if not matching and name != names[0] and recover_single_clip():
            continue
        if len(matching) != 1 or not assets.rename_loaded_asset(matching[0], path):
            raise RuntimeError(f"Could not resolve {name} from {source.name}.")

    mesh = assets.load_asset(f"{directory}/{names[0]}")
    skeleton = mesh.get_editor_property("skeleton")
    for name in names[1:]:
        clip = assets.load_asset(f"{directory}/{name}")
        if clip.get_editor_property("skeleton") != skeleton:
            raise RuntimeError(f"{name} does not use the imported skeleton.")
    if not assets.save_directory(directory, only_if_is_dirty=True):
        raise RuntimeError(f"Could not save {directory}.")


def apply_blockout_surfaces():
    roles = ("Ground036", "Asphalt021", "Concrete034")
    materials = [(unreal.Name(f"CrossroadsSurface_{role}"), unreal.load_asset(f"{SURFACES}/M_{role}"))
                 for role in roles]
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for actor in actors.get_all_level_actors():
        if not isinstance(actor, unreal.StaticMeshActor):
            continue
        component = actor.get_component_by_class(unreal.StaticMeshComponent)
        mesh = component.get_editor_property("static_mesh")
        if not mesh or component.get_material(0) != mesh.get_material(0):
            continue
        for tag, material in materials:
            if material and actor.actor_has_tag(tag):
                component.set_material(0, material)
                break


def prepare_legacy_map():
    """Build the original standalone defense test map on explicit request."""
    runpy.run_path(str(TOOLS / "build_crossroads.py"), run_name="__main__")
    runpy.run_path(str(TOOLS / "place_crossroads_supplies.py"), run_name="__main__")
    runpy.run_path(str(TOOLS / "place_crossroads_pois.py"), run_name="__main__")
    runpy.run_path(str(TOOLS / "place_crossroads_structures.py"), run_name="__main__")
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save {LEVEL}.")

    import_surfaces()
    apply_blockout_surfaces()
    if not levels.save_current_level():
        raise RuntimeError(f"Could not save the surfaces in {LEVEL}.")


def import_viewmodel_cloth():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    name = "M_PlayerArmCloth"
    if assets.does_asset_exist(f"{VIEWMODEL}/{name}"):
        return

    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, VIEWMODEL, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("used_with_skeletal_mesh", True)
    edit = unreal.MaterialEditingLibrary
    uv = edit.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -500, 0)
    color = edit.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -500, 180)
    color.set_editor_property("parameter_name", unreal.Name("GearColor"))
    color.set_editor_property("default_value", unreal.LinearColor(0.16, 0.16, 0.16, 1.0))
    camo = edit.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -500, 360)
    camo.set_editor_property("parameter_name", unreal.Name("Camo"))
    cloth = edit.create_material_expression(material, unreal.MaterialExpressionCustom, -200, 0)
    inputs = []
    for pin_name in ("UV", "Tint", "Camo"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", unreal.Name(pin_name))
        inputs.append(pin)
    cloth.set_editor_property("inputs", inputs)
    cloth.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    cloth.set_editor_property("code", """
        float2 fabric = UV * 720.0;
        float grain = sin(fabric.x) * cos(fabric.y);
        float weave = 1.0 + 0.05 * grain * saturate(1.0 - length(fwidth(fabric)) * 0.25);
        float patches = sin(UV.x * 63.0 + cos(UV.y * 35.0))
                      + cos(UV.y * 73.0 + sin(UV.x * 43.0));
        float pattern = lerp(0.55, 1.25, smoothstep(-0.2, 0.2, patches));
        return Tint.rgb * weave * lerp(1.0, pattern, Camo);
    """)
    normal = edit.create_material_expression(material, unreal.MaterialExpressionVertexNormalWS, -500, 540)
    thickness = edit.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -500, 660)
    thickness.set_editor_property("parameter_name", unreal.Name("ThicknessCm"))
    offset = edit.create_material_expression(material, unreal.MaterialExpressionMultiply, -200, 540)
    roughness = edit.create_material_expression(material, unreal.MaterialExpressionConstant, -200, 240)
    roughness.set_editor_property("r", 0.88)
    if not (edit.connect_material_expressions(normal, "", offset, "A")
            and edit.connect_material_expressions(thickness, "", offset, "B")
            and edit.connect_material_property(offset, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
            and edit.connect_material_expressions(uv, "", cloth, "UV")
            and edit.connect_material_expressions(color, "", cloth, "Tint")
            and edit.connect_material_expressions(camo, "", cloth, "Camo")
            and edit.connect_material_property(cloth, "", unreal.MaterialProperty.MP_BASE_COLOR)
            and edit.connect_material_property(roughness, "", unreal.MaterialProperty.MP_ROUGHNESS)):
        raise RuntimeError("Could not connect the viewmodel cloth material.")
    edit.recompile_material(material)
    if not assets.save_loaded_asset(material):
        raise RuntimeError("Could not save the viewmodel cloth material.")


def import_dressed_viewmodel(directory, names, source, *pistol_sources):
    generated = TOOLS.parent / "Saved" / "GeneratedArt"
    import_skeletal_pack(directory, names, source, generated / f"{names[0]}.glb",
                         "prepare_viewmodel_gear", *pistol_sources)
    mesh = unreal.load_asset(f"{directory}/{names[0]}")
    slots = [str(slot.get_editor_property("material_slot_name")) for slot in mesh.get_editor_property("materials")]
    if not all(any(section in slot for slot in slots) for section in ("ViewmodelSleeves", "ViewmodelGloves")):
        raise RuntimeError(f"{names[0]} is missing gear material slots.")


def import_sidearm():
    sidearm = SOURCE / "Weapons" / "SM_CrossroadsSidearm.glb"
    import_dressed_viewmodel(VIEWMODEL,
        ("SK_SidearmViewmodel", "ViewmodelIdle", "ViewmodelWalk", "ViewmodelFire", "ViewmodelReload", "ViewmodelReloadEmpty"),
        SOURCE / "Weapons" / "fps_pistol_animations.glb", sidearm, SOURCE / "Weapons" / "SM_Magazine.glb")
    import_asset(sidearm, BUILDING, unreal.StaticMesh)
    shot = SOURCE / "Audio" / "SW_SidearmShot.wav"
    if shot.is_file():
        import_asset(shot, WEAPON_AUDIO, unreal.SoundWave, replace_existing=True)


def import_rifle():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    destination = ART + "/Arsenal/WoodenBolt"
    if not assets.does_asset_exist(destination + "/World"):
        path = TOOLS.parent / "Saved" / "GeneratedArt" / "WoodenBolt" / "World.glb"
        path.parent.mkdir(parents=True, exist_ok=True)
        glb = runpy.run_path(str(TOOLS / "prepare_sidearm_glb.py"))
        runpy.run_path(str(TOOLS / "arsenal_world_mesh.py"))["flatten"](
            glb, SOURCE / "Weapons" / "wooden_bolt_rifle.glb", path)
        model, binary = glb["read_glb"](path)
        for material in model["materials"]:
            specular = material["extensions"].pop("KHR_materials_pbrSpecularGlossiness")
            material["pbrMetallicRoughness"] = {"baseColorTexture": specular["diffuseTexture"],
                                                "metallicFactor": 0.1, "roughnessFactor": 0.65}
        for key in ("extensionsUsed", "extensionsRequired"):
            model[key] = [name for name in model.get(key, []) if name != "KHR_materials_pbrSpecularGlossiness"]
            if not model[key]:
                del model[key]
        glb["write_glb"](path, model, binary)
        import_asset(path, destination, unreal.StaticMesh)
    import_dressed_viewmodel(RIFLE_VIEWMODEL, ("SK_SniperViewmodel", "SniperHold", "SniperFire", "SniperReload"),
                            SOURCE / "Weapons" / "SK_SniperViewmodel.glb")
    world_rifle = SOURCE / "Weapons" / "SM_CrossroadsSniper.glb"
    import_asset(world_rifle, ART + "/SniperSurface", unreal.StaticMesh)


def import_characters():
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    for animal in sorted((SOURCE / "Wildlife").glob("*.xz")):
        directory = f"{ART}/Wildlife/{animal.stem}"
        if all(assets.does_asset_exist(f"{directory}/{asset}") for asset in ("Body", "WildMove")):
            continue
        path = TOOLS.parent / "Saved" / "GeneratedArt" / "Wildlife" / (animal.stem + ".glb")
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(lzma.decompress(animal.read_bytes()))
        import_skeletal_pack(directory, ("Body", "WildMove"), path)
    for model in ("Ellis","Mack","Kit","Pax","Ash","Rowan","Hood","Brick","Track"):
        clips = ("Body","ResidentIdle","ResidentWalk") if model in ("Hood","Brick","Track") else ("Body","ResidentIdle")
        import_skeletal_pack(f"{ART}/Residents/{model}", clips, SOURCE/"Residents"/(model+".glb"))
    for role, filename in (("Hound", "zombie_dog.glb"), ("Toxic", "toxic_zombie_2_idle.glb")):
        import_skeletal_pack(f"{ART}/Enemies/{role}", ("SK_"+role, role+"Loop"),
                             SOURCE / "Enemy" / filename, TOOLS.parent / "Saved" / "GeneratedArt" / f"{role}.glb",
                             "prepare_encounter_enemy", role)
    generated = TOOLS.parent / "Saved" / "GeneratedArt"
    import_skeletal_pack(PLAYER, (
        "SK_Survivor", "SurvivorIdle", "SurvivorWalk", "SurvivorRun", "SurvivorJump",
        "SurvivorCrouchIdle", "SurvivorCrouchMove", "SurvivorProneIdle", "SurvivorProneMove",
    ), SOURCE / "Survivor" / "SK_Survivor.glb")
    import_skeletal_pack(ZOMBIE,
        ("SK_StationZombie", "StationZombieIdle", "StationZombieWalk", "StationZombieAttack"),
        SOURCE / "Enemy" / "zombie_rigged__animated.glb", generated / "StationZombie.glb", "prepare_zombie_glb")


def import_consumables():
    folder = SOURCE / "Consumables"
    dest = ART + "/Consumables"
    for mesh in sorted(folder.glob("*.glb")):
        if mesh.stem != "UseActions":
            import_asset(mesh, dest + "/" + mesh.stem, unreal.StaticMesh, refresh_if_source_changed=True)
    for icon in sorted(folder.glob("Icon*.png")):
        import_asset(icon, dest + "/Icons", unreal.Texture2D, refresh_if_source_changed=True)
    actions = dest + "/UseActions"
    import_skeletal_pack(actions, ("UseBody", "Sip", "Smoke", "Swallow", "Inject"), folder / "UseActions.glb")
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    body = assets.load_asset(PLAYER + "/SK_Survivor").get_editor_property("skeleton")
    source = assets.load_asset(actions + "/UseBody").get_editor_property("skeleton")
    body.add_compatible_skeleton(source)
    assets.save_loaded_asset(body)


def import_interface():
    tools = ("Pick", "Hatchet", "FireAxe", "Shovel", "Chainsaw")
    output = TOOLS.parent / "Saved" / "GeneratedArt" / "FieldTools"
    runpy.run_path(str(TOOLS / "field_tool_grips.py"))["prepare"](SOURCE, output, tools)
    for name in tools:
        package = f"{ART}/FieldTools/{name}"
        for mesh in (SOURCE / "FieldTools" / (name + ".glb"), output / name / "Held.glb"):
            import_asset(mesh, package, unreal.StaticMesh, refresh_if_source_changed=True)
    for row in ("ChainUpper", "ChainLower"):
        import_asset(SOURCE / "FieldTools" / (row + ".glb"), ART + "/FieldTools/Chainsaw",
                     unreal.StaticMesh, refresh_if_source_changed=True)
    import_inventory_icons()
    for icon in sorted((SOURCE / "Interface").glob("T_UI_*.png")):
        import_asset(icon, ART + "/Interface", unreal.Texture2D,
                     refresh_if_source_changed=icon.stem in ("T_UI_CrossroadsMap", "T_UI_ModernTools"))
    import_asset(SOURCE / "Interface" / "T_UI_GearAtlas.jpg", ART + "/Interface", unreal.Texture2D)
    if not os.environ.get("SURVIVAL_PREPARED_MARKER"):
        import_local_medicine_sheet()


def import_acoustics():
    directory = "/Game/Audio/Crossroads"
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    for source in sorted((SOURCE / "Audio").glob("*.wav")):
        stem = source.stem
        if stem == "SW_SidearmShot":
            continue
        wave = import_asset(SOURCE / "Audio" / (stem + ".wav"), directory, unreal.SoundWave,
                            refresh_if_source_changed=True)
        loop = stem in {"Birds", "Night", "Rain", "RoomTone", "Wind", "Gust", "Brook"}
        if wave.get_editor_property("looping") != loop:
            wave.set_editor_property("looping", loop)
            if not assets.save_loaded_asset(wave):
                raise RuntimeError("Could not save looping flag for " + stem)


def build_region(force_structures=False, force_biomes=False):
    import_acoustics()
    weather = runpy.run_path(str(TOOLS / "weather_art.py"))
    weather["prepare"]()
    runpy.run_path(str(TOOLS / "winter_foliage.py"))["prepare"](weather["PACKAGE"], weather["climate_node"])
    import_surfaces()
    import_building()
    prepare_region = runpy.run_path(str(TOOLS / "prepare_region.py"))["prepare_region"]
    marker = TOOLS.parent/"Saved"/"WorldBake"/"RiparianAppearance.sha256"
    inputs = runpy.run_path(str(TOOLS/"fab_biomes.py"))
    revision = inputs["biome_input_revision"](TOOLS.parent)
    changed = not marker.is_file() or marker.read_text(encoding="ascii") != revision
    region = prepare_region(TOOLS, unreal.load_asset(f"{SURFACES}/M_Ground036"), import_asset, make_material,
                          force_structures, force_biomes or changed or not (marker.parent/"regional-merged.r16").is_file())
    runpy.run_path(str(TOOLS / "faction_sites.py"))["place"](TOOLS)
    if changed:
        marker.write_text(revision,encoding="ascii")
    return region


def prepare_vehicle_glass():
    directory = ART + "/Vehicles"
    name = "M_ClearCabGlass"
    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    if assets.does_asset_exist(f"{directory}/{name}"):
        return
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, directory, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)
    editing = unreal.MaterialEditingLibrary
    tint = editing.create_material_expression(material, unreal.MaterialExpressionConstant3Vector)
    tint.set_editor_property("constant", unreal.LinearColor(.16, .21, .23, 1.))
    opacity = editing.create_material_expression(material, unreal.MaterialExpressionConstant)
    opacity.set_editor_property("r", .035)
    editing.connect_material_property(tint, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    editing.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    editing.recompile_material(material)
    if not assets.save_loaded_asset(material):
        raise RuntimeError("Could not save the vehicle windshield material.")


def prepare(force_structures=False, force_biomes=False):
    failures = []
    def import_arsenal():
        runpy.run_path(str(TOOLS / "prepare_arsenal.py"))["prepare"](TOOLS, SOURCE, ART, import_asset, import_skeletal_pack)
        runpy.run_path(str(TOOLS / "weapon_handling.py"))["prepare"]()
    def import_vehicles():
        prepare_vehicle_glass()
        output = TOOLS.parent / "Saved" / "GeneratedArt" / "Vehicles"
        glb = runpy.run_path(str(TOOLS / "vehicle_meshes.py"))["prepare"](output, TOOLS)
        runpy.run_path(str(TOOLS / "fleet_meshes.py"))["prepare"](SOURCE / "Fleet", output, glb["write_glb"])
        flatten = runpy.run_path(str(TOOLS / "arsenal_world_mesh.py"))["flatten"]
        for name in ("car_battery", "solar_panel", "generator_lp"):
            flatten(glb, SOURCE / "Electrical" / (name + ".glb"), output / (name + ".glb"))
        for path in sorted(output.glob("*.glb")):
            import_asset(path, ART + "/Vehicles/" + path.stem, unreal.StaticMesh, refresh_if_source_changed=True)
    def import_archery():
        runpy.run_path(str(TOOLS / "prepare_archery.py"))["prepare"](TOOLS, SOURCE, ART, import_asset)
        runpy.run_path(str(TOOLS / "weapon_handling.py"))["prepare_palms"]()
    if os.environ.get("SURVIVAL_PREPARED_MARKER"):
        import equipment_art
        equipment_art.prepare()
    for label, action in (("vehicles", import_vehicles), ("viewmodel cloth", import_viewmodel_cloth),
                          ("sidearm", import_sidearm), ("rifle", import_rifle), ("arsenal", import_arsenal), ("bows and knife", import_archery),
                          ("characters", import_characters), ("consumables", import_consumables), ("interface", import_interface)):
        unreal.log(f"Crossroads: importing {label}.")
        try:
            action()
        except Exception as error:
            failures.append(f"{label}: {error}")
            unreal.log_error(traceback.format_exc())
    unreal.log("Crossroads: baking the region and saving its external actors.")
    map_path = build_region(force_structures, force_biomes)
    if failures:
        raise RuntimeError("Incomplete Crossroads imports: " + ", ".join(failures))
    if marker := os.environ.get("SURVIVAL_PREPARED_MARKER"):
        Path(marker).write_text(map_path, encoding="utf-8")


if __name__ == "__main__":
    prepare()
