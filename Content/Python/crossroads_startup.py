"""Prepare Crossroads once per set of source files in interactive Unreal Editor."""

import hashlib
import os
from pathlib import Path
import runpy
import traceback

import unreal


REGION = "/Game/Maps/L_CrossroadsRelief"
READY_TAG = "CrossroadsRegionReady"


def open_level(path):
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    world = editor.get_editor_world()
    return (world and world.get_path_name().split(".")[0] == path) or levels.load_level(path)


def region_is_ready():
    if not open_level(REGION):
        return False
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    loaded = actors.get_all_level_actors()
    anchors = {str(tag) for actor in loaded if actor.get_class().get_name() == "SurvivalOutpost" for tag in actor.tags}
    expected = {f"CrossroadsFaction_{i}_0" for i in range(13)} | {f"CrossroadsFaction_{i}_1" for i in range(6,9)}
    return expected <= anchors and any(actor.actor_has_tag(unreal.Name(READY_TAG)) for actor in loaded)


def prepare_if_needed():
    project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    stamp = project / "Saved" / "CrossroadsPreparation.sha256"
    sources = list(path for path in (project / "Tools").iterdir() if path.suffix in (".py", ".json"))
    sources.extend((project / "Tools" / "ArsenalBindings").glob("*.usda.gz"))
    sources.extend(path for path in (project / "Source" / "SurvivalWorldEditor").rglob("*") if path.is_file())
    sources.extend(path for path in (project / "SourceArt" / "Crossroads").rglob("*") if path.is_file())
    medicine_sheet = project / "SourceArt" / "Local" / "MedicineSheet.png"
    if medicine_sheet.is_file():
        sources.append(medicine_sheet)
    digest = hashlib.sha256()
    digest.update(Path(__file__).read_bytes())
    for path in sorted(sources):
        digest.update(path.relative_to(project).as_posix().encode("utf-8"))
        with path.open("rb") as source:
            for chunk in iter(lambda: source.read(1024 * 1024), b""):
                digest.update(chunk)
    for path in sorted((project/"Content/Crossroads/Interiors").glob("BP_*.uasset")):
        digest.update(path.name.encode())
    metro = runpy.run_path(str(project/"Tools"/"place_rail.py"))
    for pack in ("CitySampleBuildings", "OvergrownFactoryENV", *metro["pack_roots"](project)):
        for path in sorted((project / "Content" / pack).rglob("*.uasset")):
            digest.update(path.relative_to(project).as_posix().encode("utf-8"))
            stat = path.stat()
            digest.update(f"{stat.st_size}:{stat.st_mtime_ns}".encode())
    inputs = runpy.run_path(str(project/"Tools"/"fab_biomes.py"))
    digest.update(inputs["biome_input_revision"](project).encode())
    revision = digest.hexdigest()

    assets = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    fleet = runpy.run_path(str(project / "Tools" / "fleet_meshes.py"))["FLEET"]
    vehicles = [name+tag for name,tags in fleet.items() for tag in tags]+["ConversionMotor"]
    required = tuple(f"/Game/Art/Crossroads/Vehicles/{n}/{n}" for n in vehicles) + tuple(f"/Game/Art/Crossroads/Vehicles/{n}/{n}" for n in
                     ("BicycleHLOD", "ScooterHLOD", "ScooterFrame", "ScooterWheel", "ScooterBars",
                      "ScooterBattery", "ScooterBasket", "car_battery", "solar_panel", "generator_lp")) + (
        REGION,
        "/Game/Art/Crossroads/Vehicles/M_ClearCabGlass",
        "/Game/Art/Crossroads/Consumables/UseActions/Inject",
        "/Game/Art/Crossroads/Consumables/Cigarette/Cigarette",
        "/Game/Art/Crossroads/Consumables/Icons/IconVicodin",
        "/Game/Art/Crossroads/Arsenal/WoodenBolt/World",
        "/Game/Art/Crossroads/World/SM_WarehouseDoorwayShell",
        "/Game/Art/Crossroads/World/SM_WeatheredShelf",
        "/Game/Art/Crossroads/World/SM_SchoolDesk",
        "/Game/Art/Crossroads/World/Props/ScavengeCrate/SM_ScavengeCrate",
        "/Game/Art/Crossroads/World/Props/FuelPumpSolid/SM_FuelPumpSolid",
        "/Game/Art/Crossroads/Player/SK_Survivor",
        "/Game/Art/Crossroads/DressedSniper/SK_SniperViewmodel",
        "/Game/Art/Crossroads/SniperSurface/SM_CrossroadsSniper",
        "/Game/Art/Crossroads/DressedSniper/SniperHold",
        "/Game/Art/Crossroads/DressedSniper/SniperFire",
        "/Game/Art/Crossroads/DressedSniper/SniperReload",
        "/Game/Art/Crossroads/StationZombie/SK_StationZombie",
        "/Game/Art/Crossroads/DressedSidearm/SK_SidearmViewmodel",
        "/Game/Art/Crossroads/DressedSidearm/M_PlayerArmCloth",
        "/Game/Art/Crossroads/Building/SM_CrossroadsSidearm",
        "/Game/Art/Crossroads/DressedSidearm/ViewmodelIdle",
        "/Game/Art/Crossroads/DressedSidearm/ViewmodelWalk",
        "/Game/Art/Crossroads/DressedSidearm/ViewmodelFire",
        "/Game/Art/Crossroads/DressedSidearm/ViewmodelReload",
        "/Game/Art/Crossroads/DressedSidearm/ViewmodelReloadEmpty",
        "/Game/Art/Crossroads/Building/M_BuildPlan",
        "/Game/Art/Crossroads/Building/M_CrossroadsTimber",
    )
    required += tuple(f"/Game/Art/Crossroads/FieldTools/{name}/{asset}"
                      for name in ("Pick", "Hatchet", "FireAxe", "Shovel", "Chainsaw") for asset in (name,"Held"))
    required += ("/Game/Art/Crossroads/FieldTools/Chainsaw/ChainUpper",
                 "/Game/Art/Crossroads/FieldTools/Chainsaw/ChainLower",
                 "/Game/Art/Crossroads/Interface/T_UI_CrossroadsMap",
                 "/Game/Art/Crossroads/Interface/T_UI_ModernTools")
    required += tuple(f"/Game/Art/Crossroads/Residents/{model}/{asset}"
                      for model in ("Ellis","Mack","Kit","Pax","Ash","Rowan","Hood","Brick","Track")
                      for asset in (("Body","ResidentIdle","ResidentWalk") if model in ("Hood","Brick","Track")
                                    else ("Body","ResidentIdle")))
    required += tuple("/Game/Audio/Crossroads/" + wave.stem for wave in (project/"SourceArt/Crossroads/Audio").glob("*.wav")
                      if wave.stem != "SW_SidearmShot")
    required += ("/Game/Art/Crossroads/Weather/Snowpack", "/Game/Art/Crossroads/Weather/FoliageFrost")
    required += tuple(
        f"/Game/Art/Crossroads/World/Landmarks/{name}/SM_{name}"
        for name in ("AircraftHangar", "CommunityPitch", "PitchEntranceSign", "RadiationSign",
                     "RunwayMarkings", "WeatheredBusStop",
                     "YardTransformer")
    )
    required += tuple(
        f"/Game/Art/Crossroads/World/Communications/{name}/SM_{name}"
        for name in ("RepeaterMast", "CheckpointWall", "TimberWire", "RoadSpikes")
    )
    required += tuple(f"/Game/Art/Crossroads/World/SurveyDetail/{name}/SM_{name}"
                      for name in ("AbandonedVan",))
    required += tuple(f"/Game/Art/Crossroads/World/SurveyAccess/{name}/SM_{name}"
                      for name in ("SkalkaTower", "LaitseStation", "SubstationHouse", "RuinedTerminal", "RuinedAirportShop"))
    required += tuple(
        f"/Game/Art/Crossroads/Inventory/T_Item_{name}"
        for name in ("Sidearm", "Food", "Water", "Bandage", "Timber", "Stone", "Cloth", "Rounds", "TimberDoor", "Rifle", "RifleRounds", "BuilderGuide", "ScavengerNotes", "DressingSchematic", "FieldDressing",
                     "RifleStock", "RifleReceiver", "RifleBarrel", "RifleOptic")
    )
    required += tuple(
        f"/Game/Art/Crossroads/Interface/{icon.stem}"
        for icon in (project / "SourceArt" / "Crossroads" / "Interface").glob("T_UI_*.png")
    )
    required += ("/Game/Art/Crossroads/Arsenal/M_InfraredView", "/Game/Art/Crossroads/Arsenal/M_AimFocus")
    required += tuple(f"/Game/Art/Crossroads/Arsenal/{name}/{name}" for name in
                      ("ReflexWindow", "InfraredWindow", "VariableEyepiece", "RailReflex", "HoloWindow", "ThermalSight", "Foregrip", "ExtendedTube"))
    required += ("/Game/Art/Crossroads/Interface/T_UI_GearAtlas", "/Game/Art/Crossroads/Arsenal/M_RemovedPart")
    for animal in ("Pig", "Bear", "Wolf", "Elk", "Snake", "Rooster", "Dove", "Pigeon", "Bluebird",
                   "RoosterFlight", "DoveFlight", "PigeonFlight", "BluebirdFlight"):
        required += tuple(f"/Game/Art/Crossroads/Wildlife/{animal}/{asset}" for asset in ("Body", "WildMove"))
    for model in ("PrimitiveBow", "WoodenBow", "CompoundBow", "Crossbow", "Knife"):
        directory = "FieldHands" if model == "Knife" else "NockHands"
        roles = ("World", "Rig0", "Presentation0") if model=="Knife" else ("World","Rig0","Presentation0","NockFumble")
        required += tuple(f"/Game/Art/Crossroads/Arsenal/{model}/{directory}/{asset}" for asset in roles)
    for model in ("Sidearm", "Sniper", "AK12", "HK416", "MP7", "Scorpion", "Python357", "Makarov", "ScrapRifle", "DesertEagle", "PumpShotgun"):
        directory = f"/Game/Art/Crossroads/Arsenal/{model}"
        rig, idle = {"Sidearm": ("SK_SidearmViewmodel", "ViewmodelIdle"),
                     "Sniper": ("SK_SniperViewmodel", "SniperHold")}.get(model, ("Rig0", "Presentation0"))
        portable = model in ("AK12", "HK416", "MP7", "Scorpion", "Python357", "DesertEagle", "PumpShotgun")
        if model in ("AK12","HK416","MP7","Scorpion"):
            geometry,rigs = "SightSurface","SightActions"
        elif model == "ScrapRifle":
            geometry,rigs = "SightSurface","CombinedArms"
        elif model in ("Python357", "DesertEagle", "PumpShotgun"):
            geometry, rigs = "ServiceSurface", "SurvivorGrip"
        elif model in ("Makarov","Sidearm"):
            geometry,rigs = "OpticSurface","OpticArms"
        else:
            geometry,rigs = "Assembly/Geometry","FittedArms"
        if model == "Python357":
            required += tuple(f"{directory}/{rigs}/Insert{i}" for i in range(1,6))
        if portable:
            required += tuple(f"{directory}/{rigs}/{role}" for role in ("Idle", "Walk", "Fire", "Reload"))
        required += (f"{directory}/{rigs}/{rig}", f"{directory}/{rigs}/{idle}", f"{directory}/{geometry}/World")
    required += tuple(f"/Game/Art/Crossroads/World/Props/{name}/SM_{name}"
                      for name in ("OfficeWorkstation", "OfficeFiles", "OfficeDrawer", "OfficeCooler"))
    required += tuple(f"/Game/Art/Crossroads/World/M_RegionFinish_{name}"
                      for name in ("Concrete", "StationBrick", "ShopTile", "WeatheredBoards"))
    required += tuple(f"/Game/Art/Crossroads/World/Region/{name}/SM_{name}" for name in (
        "CornerShop", "SubstationSwitchgear", "TransmissionPylon", "TransmissionCable",
        "BurnedSedan", "BurnedCompact", "RustedTruck", "SixTwelveShop", "SixTwelveCanopy",
        "StoneFacade", "OfficeFacade", "Storefront",
    ))
    required += (metro["LEVEL"],)
    required += tuple(f"/Game/Art/Crossroads/World/Parish/SM_{name}/SM_{name}"
                      for name in ("TimberLeaf", "GlazedLeaf", "ServiceLeaf", "RoofLadder", "ParishUpperChurch"))
    prop_materials = runpy.run_path(str(project / "Tools" / "world_prop_materials.py"))
    required += tuple(prop_materials["required_packages"](project / "SourceArt" / "Crossroads" / "World"))
    if medicine_sheet.is_file():
        required += ("/Game/Art/Crossroads/Local/MedicineSheet",)
    biome_package = "/Game/Art/Crossroads/World/Biomes"
    biome_sources = project / "SourceArt" / "Crossroads" / "Biomes"
    biome_packages = [biome_package+"/MI_CrossroadsGround",biome_package+"/T_CrossroadsBiomes"]
    biome_packages.extend(f"{biome_package}/{p.stem}" for p in biome_sources.glob("*.jpg")
                         if not p.stem.startswith(("T_Sand","T_Snow")))
    biome_packages.extend(f"{biome_package}/{p.stem[3:]}/{p.stem}" for p in biome_sources.glob("SM_*.glb") if p.stem not in {"SM_WaterDisk","SM_Saguaro","SM_BirchA","SM_BirchB"})
    required += tuple(f"/Game/Art/Crossroads/Enemies/{role}/{name}" for role in ("Hound", "Toxic")
                      for name in ("SK_"+role, role+"Loop"))
    required += tuple(biome_packages) + tuple("/Game/Art/Crossroads/Weather/"+n for n in ("Climate","Rain","Snow"))
    missing_before = {path for path in required if not assets.does_asset_exist(path)}
    if (stamp.is_file() and stamp.read_text(encoding="utf-8") == revision
            and not missing_before and region_is_ready()):
        return

    unreal.log("Crossroads: preparing the default region map and assets.")
    try:
        prepare = runpy.run_path(str(project / "Tools" / "prepare_crossroads.py"))["prepare"]
        prepare(force_structures=any(path.startswith("/Game/Art/Crossroads/World/") and path not in biome_packages
                                     for path in missing_before),
                force_biomes=any(path in missing_before for path in biome_packages))
        if not region_is_ready():
            raise RuntimeError("The region did not finish preparing.")
        missing = [path for path in required if not assets.does_asset_exist(path)]
        if missing:
            raise RuntimeError("Missing prepared assets: " + ", ".join(missing))
    except Exception as error:
        unreal.log_error("Crossroads preparation failed.\n" + traceback.format_exc())
        unreal.EditorDialog.show_message("Crossroads preparation failed",
                                         f"{error}\n\nSee Saved/Logs/Survival.log for the traceback.",
                                         unreal.AppMsgType.OK)
        return
    stamp.parent.mkdir(parents=True, exist_ok=True)
    stamp.write_text(revision, encoding="utf-8")
    unreal.log("Crossroads: region ready. You can press Play.")


def schedule_preparation():
    # Packaging runs the same preparation itself before cooking.
    command_line = unreal.SystemLibrary.get_command_line()
    _, switches, params = unreal.SystemLibrary.parse_command_line(command_line)
    if (os.environ.get("SURVIVAL_PREPARED_MARKER")
            or any(key.lower() == "run" for key in params)
            or any(switch.lower() in {"game", "run"} for switch in switches)):
        return

    def prepare_after_editor_load(_delta_seconds):
        editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
        registry = unreal.AssetRegistryHelpers.get_asset_registry()
        if not editor.get_editor_world() or registry.is_loading_assets():
            return

        unreal.unregister_slate_post_tick_callback(handle)
        import equipment_art
        equipment_art.prepare()
        prepare_if_needed()

    handle = unreal.register_slate_post_tick_callback(prepare_after_editor_load)
