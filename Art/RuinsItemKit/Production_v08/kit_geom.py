"""Centimetre-based modelling tools for the camp supplies and relics."""
import math
import bpy
import bmesh
from mathutils import Vector

TAU = math.tau
PALETTE = {
    'limestone': (.63,.49,.32), 'ivory': (.78,.64,.47), 'slate': (.15,.18,.23),
    'iron': (.081,.102,.121), 'brass': (.51,.32,.14), 'gold': (.66,.43,.17),
    'silver': (.43,.42,.40), 'teal': (.065,.52,.58), 'purple': (.32,.22,.43),
    'wood': (.31,.17,.085), 'leather': (.21,.095,.049), 'cord': (.52,.36,.19),
    'linen': (.76,.66,.47), 'olive': (.225,.255,.115), 'red': (.42,.125,.087),
    'ink': (.092,.076,.059), 'parchment': (.64,.46,.27), 'blue': (.15,.22,.30),
    'glass': (.25,.32,.094), 'pearl': (.54,.46,.64),
}
def material(name):
    key = 'Relic · ' + name
    mat = bpy.data.materials.get(key)
    if mat:
        return mat
    mat = bpy.data.materials.new(key)
    mat.diffuse_color = (*PALETTE[name], 1)
    mat.use_nodes = True
    shader = mat.node_tree.nodes['Principled BSDF']
    shader.inputs['Base Color'].default_value = mat.diffuse_color
    metal = name in ('brass','iron','silver','gold')
    shader.inputs['Metallic'].default_value = .45 if metal else .03
    shader.inputs['Roughness'].default_value = .34 if name in ('glass','teal','pearl','purple') else .56 if metal else .74
    if name == 'pearl':
        shader.inputs['Coat Weight'].default_value = .36
    return mat

def bevel(obj, cm):
    if cm:
        m = obj.modifiers.new('Rounded wear edges', 'BEVEL')
        m.width = cm * .01
        m.segments = 3
        m.harden_normals = True
        w = obj.modifiers.new('Weighted face normals','WEIGHTED_NORMAL')
        w.keep_sharp = True
    return obj

def mesh(name, verts, faces, mat, edge=0):
    data = bpy.data.meshes.new(name)
    data.from_pydata([tuple(n*.01 for n in p) for p in verts], [], faces)
    bm = bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.to_mesh(data)
    bm.free()
    obj = bpy.data.objects.new(name,data)
    bpy.context.collection.objects.link(obj)
    data.materials.append(material(mat))
    return bevel(obj,edge)

def outline(name, xz, y, depth, mat, edge=.12):
    n = len(xz)
    verts = [(x, y+side*depth/2, z) for side in (-1,1) for x,z in xz]
    faces = [tuple(range(n)), tuple(range(n,n*2))]
    faces += [(i,(i+1)%n,(i+1)%n+n,i+n) for i in range(n)]
    return mesh(name,verts,faces,mat,edge)

def rings(name, loops, mat, edge=0, close=True):
    n = len(loops[0])
    faces = [(j*n+i,j*n+(i+1)%n,(j+1)*n+(i+1)%n,(j+1)*n+i)
             for j in range(len(loops)-1) for i in range(n)]
    if close:
        faces += [tuple(range(n)),tuple(range((len(loops)-1)*n,len(loops)*n))]
    return mesh(name,[p for loop in loops for p in loop],faces,mat,edge)

def turn(name, center, profile, mat, count=24, axis='Z', edge=.04):
    x,y,z = center
    loops = []
    for h,r in profile:
        loop = []
        for i in range(count):
            c,s = r*math.cos(TAU*i/count),r*math.sin(TAU*i/count)
            loop.append({'Z':(x+c,y+s,z+h),'Y':(x+c,y+h,z+s),'X':(x+h,y+c,z+s)}[axis])
        loops.append(loop)
    return rings(name,loops,mat,edge)

def line(name, points, radius, mat, closed=False):
    curve = bpy.data.curves.new(name,'CURVE')
    curve.dimensions = '3D'
    curve.resolution_u = 1
    curve.bevel_depth = radius*.01
    curve.bevel_resolution = 3
    curve.use_fill_caps = True
    spline = curve.splines.new('POLY')
    spline.points.add(len(points)-1)
    for p,co in zip(spline.points,points):
        p.co = (*[n*.01 for n in co],1)
    spline.use_cyclic_u = closed
    obj = bpy.data.objects.new(name,curve)
    bpy.context.collection.objects.link(obj)
    curve.materials.append(material(mat))
    return obj

def ellipse(name, center, rx, rz, width, mat, count=56):
    x,y,z = center
    return line(name,[(x+rx*math.cos(TAU*i/count),y,z+rz*math.sin(TAU*i/count)) for i in range(count)],width,mat,True)

def box(name, center, dims, mat, edge=.2):
    x,y,z = center
    w,d,h = (i/2 for i in dims)
    return outline(name,[(x-w,z-h),(x+w,z-h),(x+w,z+h),(x-w,z+h)],y,2*d,mat,edge)

def lens(name, center, radii, mat, count=12):
    x,y,z=center
    a,b,c=radii
    profile=[(-.97,.15),(-.64,.68),(-.12,1),(.54,.82),(.98,.12)]
    loops=[[(x+a*r*math.cos(TAU*i/count),y+b*r*math.sin(TAU*i/count),z+c*h)
        for i in range(count)] for h,r in profile]
    return rings(name,loops,mat,.04)

def badge(name,x,y,z,r,mat,sides=8):
    return turn(name,(x,y,z),[(-.24,r*.86),(-.16,r),(.12,r),(.20,r*.9)],mat,sides,'Y')

def band(name,x,y,z,rx,ry,w,mat):
    return line(name,[(x+rx*math.cos(TAU*i/48),y+ry*math.sin(TAU*i/48),z) for i in range(48)],w,mat,True)
