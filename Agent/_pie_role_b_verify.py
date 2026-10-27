import unreal


def log(message):
    unreal.log(f"[RoleBPIE] {message}")


def assert_true(condition, message):
    if not condition:
        raise RuntimeError(f"[RoleBPIE] FAIL: {message}")
    log(f"PASS: {message}")


world = unreal.EditorLevelLibrary.get_game_world()
if not world:
    raise RuntimeError("[RoleBPIE] FAIL: no PIE world")
log(f"PIE world={world.get_path_name()}")

characters = unreal.GameplayStatics.get_all_actors_of_class(
    world,
    unreal.MyCharacter,
)
assert_true(len(characters) == 1, f"exactly one MyCharacter in PIE ({len(characters)})")
character = characters[0]
inventory = character.get_editor_property("inventory_component")
run_loot = character.get_editor_property("run_loot_component")
assert_true(inventory is not None, "MyCharacter owns InventoryComponent")
assert_true(run_loot is not None, "MyCharacter owns RunLootComponent")
assert_true(
    inventory.get_editor_property("item_table")
    is unreal.load_asset("/Game/RoleB/DT_Items"),
    "InventoryComponent uses DT_Items",
)

chests = sorted(
    unreal.GameplayStatics.get_all_actors_of_class(world, unreal.LootChest),
    key=lambda actor: actor.get_actor_label(),
)
gold_pickups = unreal.GameplayStatics.get_all_actors_of_class(
    world,
    unreal.GoldPickup,
)
relic_pickups = unreal.GameplayStatics.get_all_actors_of_class(
    world,
    unreal.ItemPickup,
)
assert_true(len(chests) == 2, "two BP chest instances present")
assert_true(len(gold_pickups) == 1, "one gold pickup present")
assert_true(len(relic_pickups) == 1, "one relic pickup present")

chest = chests[0]
chest_full_bag = chests[1]
gold = gold_pickups[0]
relic = relic_pickups[0]

log(f"Chest prompt before open={chest.get_prompt(character)}")
assert_true(chest.try_open(character), "normal chest opens")
assert_true(
    inventory.get_total_item_quantity("Ammo_556") == 30,
    "chest grants Ammo_556 x30",
)
assert_true(
    inventory.get_total_item_quantity("Med_Bandage") == 2,
    "chest grants Med_Bandage x2",
)
ammo_after_chest = inventory.get_total_item_quantity("Ammo_556")
assert_true(not chest.try_open(character), "opened chest cannot be claimed twice")
assert_true(
    inventory.get_total_item_quantity("Ammo_556") == ammo_after_chest,
    "second chest interaction does not duplicate loot",
)

log(f"Gold prompt before collect={gold.get_prompt(character)}")
assert_true(gold.try_collect(character), "gold pickup collects")
assert_true(run_loot.get_gold() == 25, "gold balance becomes 25")
assert_true(not gold.try_collect(character), "gold pickup cannot be collected twice")
assert_true(run_loot.get_gold() == 25, "duplicate gold collection adds nothing")

ammo_added = inventory.add_item_auto("Ammo_556", 2070)
assert_true(ammo_added != -1, "fill remaining backpack cells")
grid_count = len(inventory.get_grid_items())
assert_true(grid_count == 36, f"6x6 backpack is full ({grid_count}/36)")

chest_prompt_full = chest_full_bag.get_prompt(character)
log(f"Full-bag chest prompt={chest_prompt_full}")
assert_true(
    chest_prompt_full == "背包空间不足",
    "full-bag chest reports insufficient space",
)
ammo_before_rejected_chest = inventory.get_total_item_quantity("Ammo_556")
assert_true(
    not chest_full_bag.try_open(character),
    "full-bag chest remains closed",
)
assert_true(
    inventory.get_total_item_quantity("Ammo_556")
    == ammo_before_rejected_chest,
    "rejected chest does not partially grant loot",
)

relic_prompt_full = relic.get_prompt(character)
log(f"Full-bag relic prompt={relic_prompt_full}")
assert_true(
    relic_prompt_full == "背包空间不足",
    "full-bag relic reports insufficient space",
)
assert_true(not relic.try_pickup(character), "full-bag relic is rejected")
assert_true(not relic.is_collected(), "rejected relic remains collectible")
assert_true(
    inventory.get_total_item_quantity("Relic_Small") == 0,
    "rejected relic adds no inventory item",
)

grid_items = inventory.get_grid_items()
assert_true(len(grid_items) == 36, "grid is still full before freeing a cell")
dropped = inventory.drop_item(grid_items[0].get_editor_property("uid"))
assert_true(len(inventory.get_grid_items()) == 35, "dropping one item frees one cell")
log(
    "Dropped item "
    f"{dropped.get_editor_property('item_id')} to retry relic pickup"
)

log(f"Relic prompt after freeing space={relic.get_prompt(character)}")
assert_true(relic.try_pickup(character), "relic pickup succeeds after freeing space")
assert_true(
    inventory.get_total_item_quantity("Relic_Small") == 1,
    "relic enters inventory",
)
assert_true(not relic.try_pickup(character), "relic pickup cannot be collected twice")

snapshot = run_loot.capture_snapshot(inventory)
assert_true(snapshot.gold == 25, "snapshot keeps 25 gold")
assert_true(len(snapshot.relics) == 1, "snapshot aggregates one relic type")
assert_true(snapshot.relics[0].quantity == 1, "snapshot relic quantity is 1")
assert_true(snapshot.total_relic_value == 80, "snapshot relic value uses DT Value=80")

log(
    "FINAL PASS: chest; duplicate chest; gold; duplicate gold; relic; "
    "duplicate relic; 36/36 full bag; full-bag chest rejection; "
    "full-bag relic rejection; retry after freeing space; snapshot"
)
