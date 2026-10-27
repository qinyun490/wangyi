import unreal


def log(message):
    unreal.log(f"[RoleBAudit] {message}")


assets = [
    "/Game/RoleB/DT_Items",
    "/Game/RoleB/DA_Chest_Basic",
    "/Game/Blueprints/BP_Chest_Basic",
    "/Game/Blueprints/BP_GoldPickup",
    "/Game/Blueprints/BP_Relic_Pickup",
    "/Game/Blueprints/BP_TestLootGameMode",
]
for path in assets:
    asset = unreal.load_asset(path)
    log(f"Asset {path}: {'OK' if asset else 'MISSING'}")

items = unreal.load_asset("/Game/RoleB/DT_Items")
log(f"DT_Items rows={items.get_row_names()}")
log(f"DT_Items columns={items.get_column_names()}")

chest_data = unreal.load_asset("/Game/RoleB/DA_Chest_Basic")
log(
    "DA_Chest_Basic "
    f"name={chest_data.get_editor_property('display_name')} "
    f"entries={len(chest_data.get_editor_property('loot_entries'))} "
    f"destroy={chest_data.get_editor_property('destroy_after_open')}"
)

for asset_path, class_path in [
    ("/Game/Blueprints/BP_Chest_Basic", "/Script/wangyi.LootChest"),
    ("/Game/Blueprints/BP_GoldPickup", "/Script/wangyi.GoldPickup"),
    ("/Game/Blueprints/BP_Relic_Pickup", "/Script/wangyi.ItemPickup"),
]:
    blueprint = unreal.load_asset(asset_path)
    generated_class = blueprint.generated_class()
    log(f"{asset_path} generated={generated_class.get_name()}")

chest_bp = unreal.load_asset("/Game/Blueprints/BP_Chest_Basic")
chest_cdo = unreal.get_default_object(chest_bp.generated_class())
chest_mesh = chest_cdo.get_editor_property("chest_mesh")
log(
    "BP_Chest_Basic CDO "
    f"data={chest_cdo.get_editor_property('chest_data').get_name()} "
    f"mesh={chest_mesh.get_editor_property('static_mesh').get_path_name()}"
)

gold_bp = unreal.load_asset("/Game/Blueprints/BP_GoldPickup")
gold_cdo = unreal.get_default_object(gold_bp.generated_class())
log(
    "BP_GoldPickup CDO "
    f"amount={gold_cdo.get_editor_property('gold_amount')} "
    f"prompt={gold_cdo.get_editor_property('ready_prompt')}"
)

relic_bp = unreal.load_asset("/Game/Blueprints/BP_Relic_Pickup")
relic_cdo = unreal.get_default_object(relic_bp.generated_class())
log(
    "BP_Relic_Pickup CDO "
    f"item={relic_cdo.get_editor_property('item_id')} "
    f"auto={relic_cdo.get_editor_property('auto_pickup_on_overlap')} "
    f"full_prompt={relic_cdo.get_editor_property('inventory_full_prompt')}"
)

character_bp = unreal.load_asset("/Game/MyMyCharacter")
character_cdo = unreal.get_default_object(character_bp.generated_class())
inventory = character_cdo.get_editor_property("inventory_component")
log(
    "MyMyCharacter CDO "
    f"table={inventory.get_editor_property('item_table').get_path_name() if inventory.get_editor_property('item_table') else 'None'} "
    f"interact={character_cdo.get_editor_property('interact_action')} "
    f"imc={character_cdo.get_editor_property('inventory_mapping_context')}"
)

game_mode_bp = unreal.load_asset("/Game/Blueprints/BP_TestLootGameMode")
game_mode_cdo = unreal.get_default_object(game_mode_bp.generated_class())
log(
    "BP_TestLootGameMode default_pawn="
    f"{game_mode_cdo.get_editor_property('default_pawn_class').get_name()}"
)

world = unreal.EditorLevelLibrary.get_editor_world()
world_settings = world.get_world_settings()
log(
    "WorldSettings default_game_mode="
    f"{world_settings.get_editor_property('default_game_mode')}"
)

for actor in unreal.EditorLevelLibrary.get_all_level_actors():
    location = actor.get_actor_location()
    log(
        f"LevelActor {actor.get_actor_label()} "
        f"class={actor.get_class().get_name()} "
        f"location=({location.x:.1f},{location.y:.1f},{location.z:.1f})"
    )
