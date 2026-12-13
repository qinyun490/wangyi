import unreal as u,json,os,csv,io
lib=u.DataTableFunctionLibrary
errors=u.RaidDesignLibrary.audit_raid_design()
if errors: raise RuntimeError(str(list(errors)))
u.log("DESIGN_CHECKS_PASSED")
root=u.load_asset("/Game/游戏数据/DA_全局规则")
def rows(table):
    return list(csv.DictReader(io.StringIO(lib.export_data_table_to_csv_string(table))))
out={field:rows(root.get_editor_property(field)) for field in ["prices","recipes","training","monsters","grades","upgrades"]}
out["items"]=rows(u.load_asset("/Game/物品/DT_物品总表"))
out["pools"]={str(k):[str(x.get_editor_property('item')) for x in v.get_editor_property('pool').get_editor_property('choices')] for k,v in root.get_editor_property('caches').items()}
with open(os.path.join(u.Paths.project_saved_dir(),"DesignAudit.json"),"w",encoding="utf8") as f:json.dump(out,f,ensure_ascii=False,indent=2)
u.log("DESIGN_OK "+str({k:len(v) for k,v in out.items()}))
