import unreal as u,os
names=dict(SupplySatchel='巡逻补给桶',TradeCache='商旅货桶',CellLocker='地牢囚具柜',ChapelReliquary='礼拜堂圣物柜',Armory='武器柜',Crate='地表木箱',Altar='地下祭坛匣',OssuaryUrn='墓室骨灰瓮')
dest='/Game/地图/遗迹/场景模型/搜刮容器'
mats=dict(Iron='铁',Copper='铜绿',Brass='金色细饰',Wood='木材',Oak='门板木材',Dark='木炭',Ivory='素色石灰岩',Slate='冷色石1',Jade='青釉陶',Red='红布',Blue='蓝布')
u.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
for key,label in names.items():
 for kind,suffix in [('Body','主体'),('Lid','活动件')]:
    name='SM_'+label+'_'+suffix
    task=u.AssetImportTask()
    task.filename=os.path.abspath(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir())+'RaidModels/'+key+kind+'.fbx')
    task.destination_path=dest
    task.destination_name=name
    task.automated=True
    task.replace_existing=True
    opt=u.FbxImportUI()
    opt.import_mesh=True
    opt.import_materials=False
    opt.import_textures=False
    opt.import_as_skeletal=False
    opt.static_mesh_import_data.combine_meshes=True
    opt.static_mesh_import_data.auto_generate_collision=kind=='Body'
    task.options=opt
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh=task.get_objects()[0]
    b=mesh.get_bounds()
    u.log('MODEL_INFO '+mesh.get_name()+' '+str(b.origin)+' '+str(b.box_extent)+' '+str([m.material_slot_name for m in mesh.static_materials]))
    assert mesh.get_name()==name and 5<b.box_extent.x<50
    for i,slot in enumerate([m.material_slot_name for m in mesh.static_materials]):
        mat=u.load_asset('/Game/地图/遗迹/场景材质/MI_'+mats[str(slot)])
        assert mat
        mesh.set_material(i,mat)
    assert u.EditorAssetLibrary.save_loaded_asset(mesh,False)
u.log('MODELS_DONE')

