import unreal

table = unreal.load_asset("/Game/RoleB/DT_Items")
unreal.log(
    "[RoleBColumns] names="
    + str(table.get_column_names())
)
unreal.log(
    "[RoleBColumns] export_names="
    + str(table.get_column_export_names())
)
unreal.log(
    "[RoleBColumns] csv="
    + table.export_to_csv_string()
)
