import unreal


ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
ASSET_LIBRARY = unreal.EditorAssetLibrary
BLUEPRINT_PATH = "/Game/Blueprints/BP_DroppedItem"
CHARACTER_SOFT_PATH = "/Game/MyMyCharacter"


def log(message):
    unreal.log(f"[RoleBDropAsset] {message}")


def load_required(path):
    asset = unreal.load_asset(path)
    if not asset:
        raise RuntimeError(f"Unable to load {path}")
    return asset


def main():
    if ASSET_LIBRARY.does_asset_exist(BLUEPRINT_PATH):
        blueprint = load_required(BLUEPRINT_PATH)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.ItemPickup)
        blueprint = ASSET_TOOLS.create_asset(
            "BP_DroppedItem",
            "/Game/Blueprints",
            unreal.Blueprint,
            factory,
        )
        if not blueprint:
            raise RuntimeError("Unable to create BP_DroppedItem")
        log("Created BP_DroppedItem")

    generated_class = blueprint.generated_class()
    if not generated_class:
        raise RuntimeError("BP_DroppedItem has no generated class")

    cdo = unreal.get_default_object(generated_class)
    cdo.set_editor_property("auto_pickup_on_overlap", False)
    cdo.set_editor_property("destroy_after_pickup", True)
    cdo.set_editor_property("pickup_prompt", "按 E 拾取丢弃物")
    cdo.set_editor_property("inventory_full_prompt", "背包空间不足")
    cdo.set_editor_property("collected_prompt", "物品已拾取")

    mesh = cdo.get_editor_property("mesh")
    mesh.set_editor_property(
        "static_mesh",
        load_required("/Engine/BasicShapes/Sphere.Sphere"),
    )
    mesh.set_editor_property(
        "relative_scale3d",
        unreal.Vector(0.28, 0.28, 0.18),
    )
    mesh.set_editor_property(
        "override_materials",
        [load_required("/Game/Materials/M_Relic_Pickup")],
    )
    if not ASSET_LIBRARY.save_loaded_asset(blueprint):
        raise RuntimeError("Unable to save BP_DroppedItem")

    character_bp = load_required(CHARACTER_SOFT_PATH)
    character_cdo = unreal.get_default_object(character_bp.generated_class())
    inventory = character_cdo.get_editor_property("inventory_component")
    inventory.set_editor_property("dropped_item_class", generated_class)
    if not ASSET_LIBRARY.save_loaded_asset(character_bp):
        raise RuntimeError("Unable to save MyMyCharacter")

    log("Bound BP_DroppedItem to MyMyCharacter.InventoryComponent")


main()
