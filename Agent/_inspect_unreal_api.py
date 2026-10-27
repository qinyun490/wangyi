import unreal


def names_containing(fragment):
    return sorted(name for name in dir(unreal) if fragment.lower() in name.lower())


for fragment in [
    "ItemDefinition",
    "ChestLootEntry",
    "ChestData",
    "LootChest",
    "GoldPickup",
    "ItemPickup",
    "DataTableFactory",
    "DataAssetFactory",
    "BlueprintFactory",
    "MaterialFactory",
]:
    unreal.log(f"[RoleBAPI] {fragment}={names_containing(fragment)}")

unreal.log(
    "[RoleBAPI] MaterialEditingLibrary="
    + str(sorted(name for name in dir(unreal.MaterialEditingLibrary) if not name.startswith("_")))
)
