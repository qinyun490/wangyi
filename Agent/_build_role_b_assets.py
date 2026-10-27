import csv
import io

import unreal


ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDITOR_ASSETS = unreal.EditorAssetLibrary
LEVEL = unreal.EditorLevelLibrary


def log(message):
    unreal.log(f"[RoleBBuild] {message}")


def fail(message):
    raise RuntimeError(f"[RoleBBuild] {message}")


def text(value):
    return value


def load_asset(path):
    asset = unreal.load_asset(path)
    if not asset:
        fail(f"Unable to load {path}")
    return asset


def create_or_load(path, asset_class, factory):
    if EDITOR_ASSETS.does_asset_exist(path):
        return load_asset(path)
    asset = ASSET_TOOLS.create_asset(
        path.rsplit("/", 1)[-1],
        path.rsplit("/", 1)[0],
        asset_class,
        factory,
    )
    if not asset:
        fail(f"Unable to create {path}")
    log(f"Created {path}")
    return asset


def save(asset):
    if asset and not EDITOR_ASSETS.save_loaded_asset(asset):
        fail(f"Unable to save {asset.get_path_name()}")


def set_first_property(object_ref, candidates, value, label, required=True):
    last_error = None
    for candidate in candidates:
        try:
            object_ref.set_editor_property(candidate, value)
            log(f"{label}: {candidate}={value}")
            return True
        except Exception as exc:
            last_error = exc
    if required:
        fail(f"{label}: no compatible property ({last_error})")
    log(f"{label}: skipped ({last_error})")
    return False


def create_color_material(name, color, unlit=False):
    path = f"/Game/Materials/{name}"
    if EDITOR_ASSETS.does_asset_exist(path):
        return load_asset(path)

    material = create_or_load(path, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property(
        "shading_model",
        unreal.MaterialShadingModel.MSM_UNLIT
        if unlit
        else unreal.MaterialShadingModel.MSM_DEFAULT_LIT,
    )

    color_node = unreal.MaterialEditingLibrary.create_material_expression(
        material,
        unreal.MaterialExpressionConstant3Vector,
        -350,
        0,
    )
    color_node.set_editor_property("constant", color)
    unreal.MaterialEditingLibrary.connect_material_property(
        color_node,
        "",
        unreal.MaterialProperty.MP_BASE_COLOR,
    )
    if unlit:
        unreal.MaterialEditingLibrary.connect_material_property(
            color_node,
            "",
            unreal.MaterialProperty.MP_EMISSIVE_COLOR,
        )
    else:
        roughness = unreal.MaterialEditingLibrary.create_material_expression(
            material,
            unreal.MaterialExpressionConstant,
            -350,
            180,
        )
        roughness.set_editor_property("r", 0.7)
        unreal.MaterialEditingLibrary.connect_material_property(
            roughness,
            "",
            unreal.MaterialProperty.MP_ROUGHNESS,
        )

    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.MaterialEditingLibrary.layout_material_expressions(material)
    save(material)
    log(f"Configured material {path}")
    return material


def set_mesh(mesh_component, mesh_path, material, scale):
    mesh = load_asset(mesh_path)
    mesh_component.set_editor_property("static_mesh", mesh)
    mesh_component.set_editor_property(
        "relative_scale3d",
        unreal.Vector(scale[0], scale[1], scale[2]),
    )
    mesh_component.set_editor_property("override_materials", [material])
    mesh_component.set_editor_property("cast_shadow", True)


def create_blueprint(name, parent_class, folder="/Game/Blueprints"):
    path = f"{folder}/{name}"
    if EDITOR_ASSETS.does_asset_exist(path):
        blueprint = load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent_class)
        blueprint = create_or_load(path, unreal.Blueprint, factory)

    if hasattr(unreal, "KismetEditorUtilities"):
        unreal.KismetEditorUtilities.compile_blueprint(blueprint)
    elif hasattr(unreal, "BlueprintEditorLibrary"):
        unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    else:
        log(f"Blueprint compiler API unavailable; using generated class for {path}")
    if not blueprint.generated_class():
        fail(f"Blueprint class not generated for {path}")
    return blueprint


def find_or_spawn(label, actor_class, location, rotation=None):
    for actor in LEVEL.get_all_level_actors():
        if actor.get_actor_label() == label:
            return actor

    actor = LEVEL.spawn_actor_from_class(
        actor_class,
        unreal.Vector(location[0], location[1], location[2]),
        rotation or unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0),
    )
    if not actor:
        fail(f"Unable to spawn {label}")
    actor.set_actor_label(label)
    log(f"Spawned {label} at {location}")
    return actor


def main():
    save_dir = "/Game/RoleB"
    if not EDITOR_ASSETS.does_directory_exist(save_dir):
        EDITOR_ASSETS.make_directory(save_dir)
    if not EDITOR_ASSETS.does_directory_exist("/Game/Materials"):
        EDITOR_ASSETS.make_directory("/Game/Materials")
    if not EDITOR_ASSETS.does_directory_exist("/Game/Blueprints"):
        EDITOR_ASSETS.make_directory("/Game/Blueprints")
    if not EDITOR_ASSETS.does_directory_exist("/Game/Input"):
        EDITOR_ASSETS.make_directory("/Game/Input")

    ground_material = create_color_material(
        "M_Ground_LootTest",
        unreal.LinearColor(0.32, 0.38, 0.42, 1.0),
        unlit=True,
    )
    chest_material = create_color_material(
        "M_Chest_Basic",
        unreal.LinearColor(0.38, 0.16, 0.05, 1.0),
    )
    gold_material = create_color_material(
        "M_Gold_Pickup",
        unreal.LinearColor(1.0, 0.58, 0.06, 1.0),
    )
    relic_material = create_color_material(
        "M_Relic_Pickup",
        unreal.LinearColor(0.82, 0.16, 0.12, 1.0),
    )

    table_path = f"{save_dir}/DT_Items"
    if EDITOR_ASSETS.does_asset_exist(table_path):
        item_table = load_asset(table_path)
    else:
        table_factory = unreal.DataTableFactory()
        table_factory.set_editor_property(
            "struct",
            unreal.ItemDefinition.static_struct(),
        )
        item_table = create_or_load(
            table_path,
            unreal.DataTable,
            table_factory,
        )
    rows = {
        "Rifle_AK": {
            "ItemID": "Rifle_AK",
            "DisplayName": "AK 步枪",
            "Value": 300,
            "SizeX": 3,
            "SizeY": 3,
            "Type": "Weapon",
            "MaxStackSize": 1,
        },
        "SMG": {
            "ItemID": "SMG",
            "DisplayName": "冲锋枪",
            "Value": 220,
            "SizeX": 2,
            "SizeY": 3,
            "Type": "Weapon",
            "MaxStackSize": 1,
        },
        "Relic_Small": {
            "ItemID": "Relic_Small",
            "DisplayName": "小型遗物",
            "Value": 80,
            "SizeX": 1,
            "SizeY": 1,
            "Type": "Relic",
            "MaxStackSize": 1,
        },
        "Relic_Big": {
            "ItemID": "Relic_Big",
            "DisplayName": "大型遗物",
            "Value": 240,
            "SizeX": 2,
            "SizeY": 2,
            "Type": "Relic",
            "MaxStackSize": 1,
        },
        "Ammo_556": {
            "ItemID": "Ammo_556",
            "DisplayName": "5.56 弹药",
            "Value": 2,
            "SizeX": 1,
            "SizeY": 1,
            "Type": "Ammo",
            "MaxStackSize": 60,
        },
        "Ammo_9mm": {
            "ItemID": "Ammo_9mm",
            "DisplayName": "9mm 弹药",
            "Value": 1,
            "SizeX": 1,
            "SizeY": 2,
            "Type": "Ammo",
            "MaxStackSize": 60,
        },
        "Med_Bandage": {
            "ItemID": "Med_Bandage",
            "DisplayName": "绷带",
            "Value": 20,
            "SizeX": 1,
            "SizeY": 1,
            "Type": "Medical",
            "MaxStackSize": 5,
        },
        "Med_Kit": {
            "ItemID": "Med_Kit",
            "DisplayName": "医疗包",
            "Value": 90,
            "SizeX": 2,
            "SizeY": 2,
            "Type": "Medical",
            "MaxStackSize": 1,
        },
        "Armor": {
            "ItemID": "Armor",
            "DisplayName": "护甲",
            "Value": 150,
            "SizeX": 2,
            "SizeY": 2,
            "Type": "Equipment",
            "MaxStackSize": 1,
        },
    }
    csv_buffer = io.StringIO(newline="")
    csv_writer = csv.writer(csv_buffer)
    csv_writer.writerow(
        [
            "---",
            "ItemID",
            "DisplayName",
            "Value",
            "Icon",
            "SizeX",
            "SizeY",
            "Type",
            "MaxStackSize",
        ]
    )
    for row_name, row_data in rows.items():
        csv_writer.writerow(
            [
                row_name,
                row_data["ItemID"],
                row_data["DisplayName"],
                row_data["Value"],
                "",
                row_data["SizeX"],
                row_data["SizeY"],
                row_data["Type"],
                row_data["MaxStackSize"],
            ]
        )
    if not item_table.fill_from_csv_string(csv_buffer.getvalue()):
        fail("DT_Items CSV population failed")
    save(item_table)
    log(f"DT_Items rows={len(rows)}, loaded={item_table.get_row_names()}")

    chest_path = f"{save_dir}/DA_Chest_Basic"
    if EDITOR_ASSETS.does_asset_exist(chest_path):
        chest_data = load_asset(chest_path)
    else:
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.ChestData)
        chest_data = create_or_load(chest_path, unreal.ChestData, factory)

    ammo_entry = unreal.ChestLootEntry()
    ammo_entry.set_editor_property("item_id", "Ammo_556")
    ammo_entry.set_editor_property("quantity", 30)
    bandage_entry = unreal.ChestLootEntry()
    bandage_entry.set_editor_property("item_id", "Med_Bandage")
    bandage_entry.set_editor_property("quantity", 2)
    chest_data.set_editor_property("display_name", text("基础补给宝箱"))
    chest_data.set_editor_property("loot_entries", [ammo_entry, bandage_entry])
    set_first_property(
        chest_data,
        ["b_destroy_after_open", "destroy_after_open", "bDestroyAfterOpen"],
        False,
        "ChestData.destroy_after_open",
    )
    save(chest_data)
    log("DA_Chest_Basic configured: Ammo_556 x30, Med_Bandage x2")

    chest_bp = create_blueprint("BP_Chest_Basic", unreal.LootChest)
    chest_cdo = unreal.get_default_object(chest_bp.generated_class())
    chest_cdo.set_editor_property("chest_data", chest_data)
    chest_mesh = chest_cdo.get_editor_property("chest_mesh")
    set_mesh(
        chest_mesh,
        "/Engine/BasicShapes/Cube.Cube",
        chest_material,
        (1.2, 0.8, 0.85),
    )
    save(chest_bp)

    gold_bp = create_blueprint("BP_GoldPickup", unreal.GoldPickup)
    gold_cdo = unreal.get_default_object(gold_bp.generated_class())
    gold_cdo.set_editor_property("gold_amount", 25)
    set_first_property(
        gold_cdo,
        [
            "b_destroy_after_pickup",
            "destroy_after_pickup",
            "bDestroyAfterPickup",
        ],
        False,
        "GoldPickup.destroy_after_pickup",
    )
    gold_cdo.set_editor_property("ready_prompt", text("按 E 拾取金币"))
    gold_cdo.set_editor_property("collected_prompt", text("金币已拾取"))
    gold_cdo.set_editor_property("unavailable_prompt", text("无法拾取金币"))
    gold_mesh = gold_cdo.get_editor_property("gold_mesh")
    set_mesh(
        gold_mesh,
        "/Engine/BasicShapes/Sphere.Sphere",
        gold_material,
        (0.38, 0.38, 0.18),
    )
    save(gold_bp)

    relic_bp = create_blueprint("BP_Relic_Pickup", unreal.ItemPickup)
    relic_cdo = unreal.get_default_object(relic_bp.generated_class())
    relic_cdo.set_editor_property("item_id", "Relic_Small")
    relic_cdo.set_editor_property("stack_count", 1)
    set_first_property(
        relic_cdo,
        [
            "b_auto_pickup_on_overlap",
            "auto_pickup_on_overlap",
            "bAutoPickupOnOverlap",
        ],
        False,
        "RelicPickup.auto_pickup_on_overlap",
    )
    set_first_property(
        relic_cdo,
        [
            "b_destroy_after_pickup",
            "destroy_after_pickup",
            "bDestroyAfterPickup",
        ],
        False,
        "RelicPickup.destroy_after_pickup",
    )
    relic_cdo.set_editor_property("pickup_prompt", text("按 E 拾取小型遗物"))
    relic_cdo.set_editor_property("inventory_full_prompt", text("背包空间不足"))
    relic_cdo.set_editor_property("collected_prompt", text("遗物已拾取"))
    relic_mesh = relic_cdo.get_editor_property("mesh")
    set_mesh(
        relic_mesh,
        "/Engine/BasicShapes/Cone.Cone",
        relic_material,
        (0.55, 0.55, 0.9),
    )
    save(relic_bp)

    game_mode_bp = create_blueprint("BP_TestLootGameMode", unreal.GameModeBase)
    character_bp = load_asset("/Game/MyMyCharacter")
    character_cdo = unreal.get_default_object(character_bp.generated_class())
    character_inventory = character_cdo.get_editor_property("inventory_component")
    character_inventory.set_editor_property("item_table", item_table)

    interact_action_path = "/Game/Input/IA_Interact"
    if EDITOR_ASSETS.does_asset_exist(interact_action_path):
        interact_action = load_asset(interact_action_path)
    else:
        input_factory = unreal.DataAssetFactory()
        input_factory.set_editor_property(
            "data_asset_class",
            unreal.InputAction,
        )
        interact_action = create_or_load(
            interact_action_path,
            unreal.InputAction,
            input_factory,
        )
    interact_action.set_editor_property(
        "value_type",
        unreal.InputActionValueType.BOOLEAN,
    )
    save(interact_action)

    mapping_path = "/Game/Input/IMC_LootTest"
    if EDITOR_ASSETS.does_asset_exist(mapping_path):
        mapping_context = load_asset(mapping_path)
    else:
        input_factory = unreal.DataAssetFactory()
        input_factory.set_editor_property(
            "data_asset_class",
            unreal.InputMappingContext,
        )
        mapping_context = create_or_load(
            mapping_path,
            unreal.InputMappingContext,
            input_factory,
        )
    mapping_context.unmap_all()
    interact_key = unreal.Key()
    interact_key.set_editor_property("key_name", "E")
    mapping_context.map_key(interact_action, interact_key)
    save(mapping_context)

    character_cdo.set_editor_property("interact_action", interact_action)
    character_cdo.set_editor_property(
        "inventory_mapping_context",
        mapping_context,
    )
    save(character_bp)

    game_mode_cdo = unreal.get_default_object(game_mode_bp.generated_class())
    game_mode_cdo.set_editor_property(
        "default_pawn_class",
        character_bp.generated_class(),
    )
    save(game_mode_bp)

    world = LEVEL.get_editor_world()
    world_settings = world.get_world_settings()
    set_first_property(
        world_settings,
        ["default_game_mode", "defaultGameMode"],
        game_mode_bp.generated_class(),
        "WorldSettings.default_game_mode",
    )

    for actor in LEVEL.get_all_level_actors():
        label = actor.get_actor_label()
        if label == "Floor":
            floor_component = actor.get_components_by_class(
                unreal.StaticMeshComponent
            )[0]
            floor_component.set_editor_property(
                "static_mesh",
                load_asset("/Engine/BasicShapes/Cube.Cube"),
            )
            floor_component.set_editor_property(
                "relative_scale3d",
                unreal.Vector(30.0, 30.0, 0.1),
            )
            floor_component.set_editor_property(
                "override_materials",
                [ground_material],
            )
            log("Floor relit with M_Ground_LootTest")
        elif label == "DirectionalLight":
            actor.set_actor_rotation(
                unreal.Rotator(roll=0.0, pitch=-50.0, yaw=-35.0),
                False,
            )
            light_component = actor.light_component
            light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            light_component.set_editor_property("intensity", 7500.0)
            log("DirectionalLight intensity set to 7500")
        elif label == "SkyLight":
            sky_component = actor.light_component
            sky_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            sky_component.set_editor_property("real_time_capture", True)
            sky_component.set_editor_property("intensity", 1.2)
            sky_component.recapture_sky()
            log("SkyLight realtime capture enabled")

    fill_light = find_or_spawn(
        "LootFillLight",
        unreal.PointLight,
        (250.0, 0.0, 320.0),
    )
    fill_light.light_component.set_mobility(
        unreal.ComponentMobility.MOVABLE
    )
    fill_light.light_component.set_editor_property("intensity", 5000.0)
    fill_light.light_component.set_editor_property(
        "attenuation_radius",
        1600.0,
    )

    find_or_spawn(
        "BP_Chest_Basic",
        chest_bp.generated_class(),
        (220.0, 0.0, 50.0),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0),
    )
    find_or_spawn(
        "BP_Chest_Basic_FullBag",
        chest_bp.generated_class(),
        (220.0, 260.0, 50.0),
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=180.0),
    )
    find_or_spawn(
        "BP_GoldPickup",
        gold_bp.generated_class(),
        (330.0, -150.0, 35.0),
    )
    find_or_spawn(
        "BP_Relic_Pickup",
        relic_bp.generated_class(),
        (360.0, 150.0, 60.0),
    )

    LEVEL.save_current_level()
    log(f"Scene saved: {world.get_path_name()}")
    log(
        "Assets: DT_Items, DA_Chest_Basic, BP_Chest_Basic, "
        "BP_GoldPickup, BP_Relic_Pickup, BP_TestLootGameMode"
    )


main()
