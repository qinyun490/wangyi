import json
from pathlib import Path
import unreal as u

project=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
items=project/'Art/RuinsItemKit/Production_v08/Items'
root='/Game/RuinsItemsV08'
tools=u.AssetToolsHelpers.get_asset_tools()
lib=u.EditorAssetLibrary
old=u.load_asset('/Game/RuinsItemKit/DT_RuinsItems')
rows={r['Name']:r for r in json.loads(u.DataTableFunctionLibrary.export_data_table_to_json_string(old))}
categories={'drop_shapes':'MonsterDrops','armor_shapes':'Armor','region_shapes':'RegionRelics'}
keys={'Guard_Key','Solar_Seal','Pump_Valve','Market_Key','Chapel_Seal','Astral_Key','RareCache_Key'}
def category(group,key):
    if key in keys:return 'Keys'
    if key in ('Gold','Credits'):return 'Currency'
    if key in ('SurveyBlade','SunMaul','LanternCaster','ScoutBow'):return 'Weapons'
    if key in ('GlowRound','StoneBolt'):return 'Ammo'
    if key=='StoneVest':return 'Armor'
    if key in ('FieldKit','FieldWrap','FocusTonic','TrailChalk','PatrolLampOil'):return 'Supplies'
    return categories.get(group,'Relics')

for record in sorted(items.glob('*/dimensions.json')):
    data=json.loads(record.read_text('utf8'))
    key=data['id']
    cat=category(data['group'],key)
    row=rows.setdefault(key,dict(Name=key,ItemID=key,DisplayName=data['name'],MaxStackSize=1 if key.endswith('Core') else 10))
    if key=='StoneVest' or data['group']=='armor_shapes':
        row.update(Type='Equipment',RequiredSlot='Armor',SizeX=2,SizeY=2,MaxStackSize=1)
        if key=='StoneVest':row['DamageTakenScale']=.85
    if key=='SurveyBlade':row.update(Type='Weapon',SizeX=1,SizeY=3,MaxStackSize=1)
    if key in ('SunSigil','AltarCrystal','RuinsShard'):
        row.update(Type='Relic',SizeY=2 if key=='AltarCrystal' else 1,ExtractionValue={'SunSigil':20,'AltarCrystal':55,'RuinsShard':5}[key],MaxStackSize=10 if key=='RuinsShard' else 1)
    for mesh in (True,False):
        name=('SM_' if mesh else 'T_')+key
        folder=root+'/'+cat+('/Meshes' if mesh else '/Icons')
        path=folder+'/'+name
        if not lib.does_asset_exist(path):
            task=u.AssetImportTask()
            task.filename=str(project/'Saved/ItemArtFBX'/(name+'.fbx') if mesh else record.parent/'Preview.png')
            task.destination_name=name
            task.destination_path=folder
            task.automated=True
            task.save=True
            if mesh:
                opt=u.FbxImportUI()
                opt.import_as_skeletal=False
                opt.import_materials=True
                opt.import_textures=False
                opt.static_mesh_import_data.combine_meshes=True
                opt.static_mesh_import_data.auto_generate_collision=False
                task.options=opt
            tools.import_asset_tasks([task])
        asset=u.load_asset(path)
        assert isinstance(asset,u.StaticMesh if mesh else u.Texture2D),path
        if not mesh:
            asset.set_editor_property('lod_group',u.TextureGroup.TEXTUREGROUP_UI)
            lib.save_loaded_asset(asset)
        row['GroundMesh' if mesh else 'Icon']=asset.get_path_name()
factory=u.DataTableFactory()
factory.struct=u.load_object(None,'/Script/wangyi.ItemDefinition')
dtpath=root+'/DT_Items'
dt=u.load_asset(dtpath) if lib.does_asset_exist(dtpath) else tools.create_asset('DT_Items',root,u.DataTable,factory)
assert u.DataTableFunctionLibrary.fill_data_table_from_json_string(dt,json.dumps(list(rows.values()),ensure_ascii=False))
assert len(u.DataTableFunctionLibrary.get_data_table_row_names(dt))==len(rows)
assert lib.save_loaded_asset(dt,False)
u.log('V08_IMPORT_COMPLETE')
