import csv
import io

import unreal


TABLE_PATH = "/Game/RoleB/DT_Items"
ROWS = [
    ("Rifle_AK", "Rifle_AK", "AK 步枪", 300, 3, 3, "Weapon", 1, 0),
    ("SMG", "SMG", "冲锋枪", 220, 2, 3, "Weapon", 1, 0),
    ("Relic_Small", "Relic_Small", "小型遗物", 80, 1, 1, "Relic", 1, 0),
    ("Relic_Big", "Relic_Big", "大型遗物", 240, 2, 2, "Relic", 1, 0),
    ("Ammo_556", "Ammo_556", "5.56 弹药", 2, 1, 1, "Ammo", 60, 30),
    ("Ammo_9mm", "Ammo_9mm", "9mm 弹药", 1, 1, 2, "Ammo", 60, 30),
    ("Med_Bandage", "Med_Bandage", "绷带", 20, 1, 1, "Medical", 5, 25),
    ("Med_Kit", "Med_Kit", "医疗包", 90, 2, 2, "Medical", 1, 100),
    ("Armor", "Armor", "护甲", 150, 2, 2, "Equipment", 1, 0),
]


def main():
    table = unreal.load_asset(TABLE_PATH)
    if not table:
        raise RuntimeError(f"Unable to load {TABLE_PATH}")

    buffer = io.StringIO(newline="")
    writer = csv.writer(buffer)
    writer.writerow(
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
            "EffectValue",
        ]
    )
    for row in ROWS:
        writer.writerow([row[0], *row[1:4], "", *row[4:]])

    if not table.fill_from_csv_string(buffer.getvalue()):
        raise RuntimeError("DT_Items CSV update failed")
    if not unreal.EditorAssetLibrary.save_loaded_asset(table):
        raise RuntimeError("DT_Items save failed")

    expected_rows = [row[0] for row in ROWS]
    loaded_rows = [str(row) for row in table.get_row_names()]
    if loaded_rows != expected_rows:
        raise RuntimeError(f"Unexpected rows: {loaded_rows}")
    if "EffectValue" not in table.get_column_names():
        raise RuntimeError("EffectValue column was not created")
    unreal.log(
        f"[RoleBEffectValues] Saved {len(loaded_rows)} rows with EffectValue"
    )


main()
