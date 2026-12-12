import unreal as u, math, collections
ed=u.get_editor_subsystem(u.LevelEditorSubsystem)
root='/Game/地图/遗迹/'
if not ed.load_level(root+'L_遗迹总图'): raise RuntimeError('打开失败')
world=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world()
streams={}
owners={}
for floor in ('地表','地下'):
    for suffix in ['']+['_'+r+str(c).zfill(2) for r in 'ABCD' for c in range(1,5)]:
        s=u.GameplayStatics.get_streaming_level(world,root+'子关卡/L_'+floor+suffix)
        level=s.get_loaded_level()
        u.EditorLevelUtils.set_level_visibility(level,True,False)
        owners[level]=(floor,suffix)
        streams[floor,suffix]=s
import json
api=u.get_editor_subsystem(u.EditorActorSubsystem)
names=dict(SupplySatchel='巡逻补给桶',TradeCache='商旅货桶',CellLocker='地牢囚具柜',ChapelReliquary='礼拜堂圣物柜',Armory='武器柜',Crate='地表木箱',Altar='地下祭坛匣',OssuaryUrn='墓室骨灰瓮')
dest='/Game/地图/遗迹/场景模型/搜刮容器'
V=u.Vector
actors=api.get_all_level_actors()
chests=[a for a in actors if isinstance(a,u.ExtractionChest)]
models={k:[u.load_asset(dest+'/SM_'+v+'_'+s) for s in ('主体','活动件')] for k,v in names.items()}
assert all(all(pair) for pair in models.values())
doors=[a.get_actor_bounds(False)[0] for a in actors if '_Leaf' in a.get_actor_label()]
starts=[a.get_actor_location() for a in actors if isinstance(a,u.PlayerStart)]
patrol=[a.get_actor_location() for a in actors if a.get_class().get_name()=='RuinsPatrolPoint']
def cell(p):
    return ('地下' if p.z < -500 else '地表','_'+chr(66-math.floor(p.y/6000))+str(math.floor(p.x/6000)+3).zfill(2))
def ray(p,q):
    h=u.SystemLibrary.line_trace_single(world,p,q,u.TraceTypeQuery.TRACE_TYPE_QUERY1,True,[],u.DrawDebugTrace.NONE,True)
    return h.to_tuple() if h else None
def free(p,extent):
    return not u.SystemLibrary.box_trace_single(world,p,p+V(0,0,.1),extent,u.Rotator(),u.TraceTypeQuery.TRACE_TYPE_QUERY1,True,[],u.DrawDebugTrace.NONE,True)
def prop(c):return c.get_editor_property('point_id')
up=V(0,0,1)
u.SystemLibrary.execute_console_command(world,'Editor.AsyncStaticMeshCompilationFinishAll')
sm=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
for key,(mesh,lid) in models.items():
    assert sm.get_simple_collision_count(mesh)>0
seen=set()
problems=[]
count=collections.Counter()
for c in chests:
    key=str(c.get_editor_property('loot_pool'))
    body=c.get_editor_property('body_mesh')
    lid=c.get_editor_property('lid_mesh')
    if not body.static_mesh:continue
    p=c.get_actor_location()
    d=c.get_actor_forward_vector()
    q=p+d*121
    a,e=c.get_actor_bounds(False)
    angle=c.get_editor_property('open_rotation')
    assert prop(c) and prop(c) not in seen
    seen.add(prop(c))
    assert c.get_editor_property('replicates') and owners[c.get_level()]==cell(p) and lid.static_mesh
    assert abs(angle.pitch)+abs(angle.yaw)>89 and abs(a.z-e.z-p.z)<1
    count[(cell(p)[0],key)]+=1
    if count[(cell(p)[0],key)]==1:
        sm=u.get_editor_subsystem(u.StaticMeshEditorSubsystem)
        u.log('PROPS_INFO '+str((key,sm.get_simple_collision_count(body.static_mesh),c.get_actor_enable_collision(),body.get_collision_response_to_channel(u.CollisionChannel.ECC_VISIBILITY),body.static_mesh.get_name(),body.get_world_location(),p)))
    def test(start,end,ignore=[]):
        h=u.SystemLibrary.line_trace_single(world,start,end,u.TraceTypeQuery.TRACE_TYPE_QUERY1,False,ignore,u.DrawDebugTrace.NONE,True)
        return h.to_tuple() if h else ()
    h=test(q+up*100,p+up*35)
    floor=test(p+up*30,p-up*35,[c])
    if not floor or abs(floor[5].z-p.z)>4:u.log('PROPS_FLOOR '+str((c.get_actor_label(),p,floor[5] if floor else None)))
    facing=q+up*102
    # 在活动件经过的扇形区域按角度抽样，用小盒扫过盖板和柜门边缘。
    pivot=c.get_editor_property('open_pivot')
    blocked=False
    for step in range(0,11):
        t=step/10
        r=u.Rotator(pitch=angle.pitch*t,yaw=angle.yaw*t)
        for distance in (8,28,54):
            if key=='OssuaryUrn' and distance>40:continue
            local=V(0,distance,60) if abs(angle.yaw)>1 else V(distance,0,4)
            half=V(7,7,55) if abs(angle.yaw)>1 else V(7,19 if key=='OssuaryUrn' else (28 if '桶' in names[key] else 42),6)
            pos=u.MathLibrary.transform_location(c.get_actor_transform(),pivot+(V(distance*math.sin(math.radians(-r.yaw)),distance*math.cos(math.radians(r.yaw)),60) if abs(angle.yaw)>1 else V(distance*math.cos(math.radians(r.pitch)),0,distance*math.sin(math.radians(r.pitch))+4)))
            if u.SystemLibrary.box_trace_single(world,pos,pos+up*.1,half,c.get_actor_rotation(),u.TraceTypeQuery.TRACE_TYPE_QUERY1,True,[c],u.DrawDebugTrace.NONE,True):
                blocked=True
    if blocked:u.log('PROPS_SWEEP '+c.get_actor_label())
    if blocked or c not in h or not floor or abs(floor[5].z-p.z)>4 or not free(q+up*102,V(40,40,85)):
        problems.append(c.get_actor_label())
        u.log('PROPS_MISS '+str((c.get_actor_label(),len(floor),str(h[9:12]),body.get_collision_profile_name(),body.get_collision_enabled(),body.get_relative_transform() if hasattr(body,'get_relative_transform') else str(a))))
u.log('PROPS_TOTAL '+str((len(chests),len(seen),len(problems),count)))
assert len(chests)==84 and len(seen)==68 and not problems

