import unreal

table = unreal.load_asset("/Game/RoleB/DT_Items")
unreal.log(
    "[RoleBTableAPI] methods="
    + str(sorted(name for name in dir(table) if not name.startswith("_")))
)
unreal.log(
    "[RoleBTableAPI] struct="
    + (
        table.get_editor_property("row_struct").get_name()
        if table.get_editor_property("row_struct")
        else "None"
    )
)
