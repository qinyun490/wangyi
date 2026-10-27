import unreal

table = unreal.load_asset("/Game/RoleB/DT_Items")
payload = (
    "---,ItemID,DisplayName,Value,Icon,SizeX,SizeY,Type,MaxStackSize\n"
    "Test_Row,Test_Row,Test,1,,1,1,Other,1\n"
)
unreal.log(f"[RoleBTableFill] payload={payload!r}")
unreal.log(
    "[RoleBTableFill] result="
    + str(table.fill_from_csv_string(payload))
)
unreal.log(f"[RoleBTableFill] rows={table.get_row_names()}")
