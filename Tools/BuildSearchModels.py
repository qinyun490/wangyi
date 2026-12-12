"""Blender 4.4 后台执行。全部尺寸为厘米，主体与盖板共用底部原点。"""
import bpy as b, math, pathlib
from math import cos,sin,pi
out=pathlib.Path(__file__).resolve().parents[1]/'Saved'/'RaidModels'
out.mkdir(exist_ok=True)
b.ops.wm.read_factory_settings(use_empty=True)
b.context.scene.unit_settings.scale_length=.01
def finish(mat,bevel=.45):
    o=b.context.object
    o.data.materials.append(b.data.materials.get(mat) or b.data.materials.new(mat))
    if bevel:
        m=o.modifiers.new('Edge','BEVEL')
        m.width=bevel
        m.segments=3
        m.harden_normals=True
def box(mat,x,y,z,a,d,h,rz=0,rx=0):
    b.ops.mesh.primitive_cube_add(size=1,location=(x,y,z))
    o=b.context.object
    o.scale=(a,d,h)
    b.ops.object.transform_apply(location=False,rotation=False,scale=True)
    o.rotation_euler=(rx,0,rz)
    finish(mat,min(.65,min(a,d,h)*.21))
def ring(mat,profile,n=48):
    verts=[(r*cos(2*pi*i/n),r*sin(2*pi*i/n),z) for r,z in profile for i in range(n)]
    faces=[]
    for j in range(len(profile)-1):
        for i in range(n):
            a,b1=j*n+i,j*n+(i+1)%n
            faces.append((a,b1,b1+n,a+n))
    m=b.data.meshes.new('Lathe')
    m.from_pydata(verts,[],faces)
    o=b.data.objects.new('Lathe',m)
    b.context.collection.objects.link(o)
    b.context.view_layer.objects.active=o
    finish(mat,0)
def hoop(mat,r,z,w):
    ring(mat,[(r-1,z),(r+.4,z),(r+1,z+.6),(r+1,z+w-.6),(r+.4,z+w),(r-1,z+w),(r-1,z)])
def disk(mat,r,z,h):
    b.ops.mesh.primitive_cylinder_add(vertices=48,radius=r,depth=h,location=(0,0,z+h/2))
    finish(mat)
def handle(mat,x,z,r):
    b.ops.mesh.primitive_torus_add(major_radius=r,minor_radius=1.25,major_segments=32,minor_segments=10,location=(x,0,z),rotation=(pi/2,0,0))
    finish(mat,0)
def save(key):
    b.ops.object.select_all(action='SELECT')
    b.context.view_layer.objects.active=b.context.selected_objects[0]
    b.ops.object.convert(target='MESH')
    b.ops.object.join()
    b.ops.object.origin_set(type='ORIGIN_CURSOR')
    b.ops.object.transform_apply(location=False,rotation=True,scale=True)
    b.ops.object.mode_set(mode='EDIT')
    b.ops.mesh.select_all(action='SELECT')
    b.ops.uv.smart_project(angle_limit=1.1,island_margin=.003)
    b.ops.object.mode_set(mode='OBJECT')
    b.context.object.name=key
    b.ops.export_scene.fbx(filepath=str(out/(key+'.fbx')),use_selection=True,add_leaf_bones=False,bake_anim=False)
    b.ops.object.delete()
for key,skin,edge in [('SupplySatchel','Wood','Iron'),('TradeCache','Oak','Brass'),('OssuaryUrn','Jade','Brass')]:
    urn=key=='OssuaryUrn'
    if urn:
        ring(skin,[(16,0),(19,3),(19,8),(28,25),(30,40),(29,48),(18,59),(16,65),(19,69),(15,69),(13,64),(15,58),(26,47),(26,28),(15,10)])
        for x in (-26,26):handle(edge,x,49,10)
        hoop(edge,18.6,3,4)
        hoop(edge,18.8,67,3)
        hoop(edge,29.7,38,4)
        for i in range(16):
            t=i*pi/8
            box(edge,29.8*cos(t),29.8*sin(t),34,1,6,6,t,pi/4)
        disk('Dark',17,7,3)
    else:
        disk('Dark',26,0,4)
        for i in range(20):
            t=pi*i/10
            box(skin,25*cos(t),25*sin(t),36,3.8,7.75,72,t)
        for z in (2,14,53,67):hoop(edge,26.9,z,4)
        for i in range(12):
            t=i*pi/6
            box(edge,28*cos(t),28*sin(t),55,1.4,2.4,2.4,t,pi/4)
        box('Blue' if key=='SupplySatchel' else 'Red',27,0,36,1.5,20,25)
        box(edge,28,0,36,1.3,11,11,0,pi/4)
        box('Jade',29,0,36,1,7,7,0,pi/4)
    save(key+'Body')
    if urn:
        disk(edge,20,70,3)
        ring(skin,[(19,73),(13,78),(6,80),(.01,80)])
        disk(edge,5,79,4)
        handle(edge,0,86,4)
    else:
        disk(skin,27,72,4)
        hoop(edge,27,72,4)
        for y in (-13,13):box(edge,0,y,76.6,44,4,1.6)
        handle(edge,0,79,5)
    save(key+'Lid')
for key,skin,edge in [('CellLocker','Iron','Copper'),('ChapelReliquary','Ivory','Brass'),('Armory','Oak','Iron'),('Altar','Slate','Brass'),('Crate','Wood','Iron')]:
    cabinet=key in ('CellLocker','ChapelReliquary','Armory')
    h=122 if cabinet else 50
    w=32 if cabinet else 42
    for sign in (-1,1):
        box(skin,0,sign*(w-2),h/2,52,4,h)
        for x in (-24,24):box(edge,x,sign*(w-1),h/2,5,5,h)
    box(skin,-24,0,h/2,4,2*w-8,h)
    box('Dark',0,0,3,48,2*w-8,5)
    for z in ([3,h-3] if cabinet else [3]):box(edge,0,0,z,55,2*w+4,5)
    if cabinet:
        for z in (42,80):box(skin,1,0,z,46,2*w-8,3)
        for z in (16,56,94):
            for y in (-12,12):box('Red' if y<0 else 'Blue',-7,y,z,24,21,12)
    else:
        for z in range(10,50,10):box(skin,24,0,z+1.75,4,2*w-8,10.85)
        for y in (-27,27):box(edge,26, y,25,3,5,50)
    save(key+'Body')
    if cabinet:
        for i in range(-3,4):
            box(skin,29,i*8,61,4,3 if key=='CellLocker' else 7.9,112)
        for y in (-27,27):box(edge,31,y,61,4,5,113)
        for z in (8,32,90,114):
            box(edge,31,0,z,4,57,5)
            for y in (-25,25):box('Brass',33.5,y,z,2,3,3,0,pi/4)
        box(edge,32,0,61,4,25,25,0,pi/4)
        box('Jade' if key!='Armory' else 'Red',34,0,61,3,17,17,0,pi/4)
        box(edge,36,21,61,7,3,14)
    else:
        for i in range(-3,4):box(skin,0,i*12,54,54,11.9,8)
        for y in (-27,27):box(edge,0,y,58,55,5,3)
        box(edge,27,0,51,4,10,16)
        box('Jade',29,0,51,2,6,6,0,pi/4)
        if key=='Altar':
            disk(edge,16,58,2)
            disk('Jade',12,60,2)
    save(key+'Lid')

