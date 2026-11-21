"""Wearable cuirasses based on the five v05 designs. Construction dimensions in cm."""

from math import asin, cos, sin, pi, radians

import bmesh
import bpy
from mathutils import Vector


ITEMS = {
    "MossGuardArmor": "苔肩巡守甲",
    "GraveGuardArmor": "叠片墓卫甲",
    "SolarArmor": "曜轮胸甲",
    "WardenPlate": "镇狱胸甲",
    "CrownGateArmor": "门阙王甲",
}

PALETTE = {
    "sand": ("C9B08D", 0.04),
    "ivory": ("E1D5BD", 0.06),
    "marble": ("DEDEE2", 0.08),
    "slate": ("757F96", 0.27),
    "steel": ("66738A", 0.36),
    "iron": ("42495B", 0.38),
    "edge": ("B9A17C", 0.52),
    "gold": ("D0AF7A", 0.54),
    "palegold": ("D7BE98", 0.5),
    "linen": ("484655", 0.03),
    "leather": ("80614C", 0.02),
    "thread": ("BEA381", 0.04),
    "moss": ("93934F", 0.0),
    "moss_hi": ("A3A264", 0.0),
    "cyan": ("6DC5CD", 0.14),
    "cyan_hi": ("A2E2DE", 0.12),
}


def material(key):
    name = "ArmorV08_" + key
    mat = bpy.data.materials.get(name)
    if mat:
        return mat
    mat = bpy.data.materials.new(name)
    rgb, metal = PALETTE[key]
    def linear(hex_pair):
        c = int(hex_pair, 16) / 255
        return c / 12.92 if c < .04045 else ((c + .055) / 1.055) ** 2.4
    rgba = tuple(linear(rgb[n:n+2]) for n in (0, 2, 4)) + (1,)
    mat.diffuse_color = rgba
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Roughness"].default_value = .42 if metal > .2 else .69
    return mat


def mesh(name, points, faces, key, bevel=0):
    data = bpy.data.meshes.new(name)
    data.from_pydata([tuple(c * .01 for c in xyz) for xyz in points], [], faces)
    data.update()
    bm = bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(data)
    bm.free()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    data.materials.append(material(key))
    if bevel:
        mod = obj.modifiers.new("Worn edges", "BEVEL")
        mod.width = .01 * bevel
        mod.segments = 2
        mod.limit_method = "ANGLE"
        mod.angle_limit = radians(24)
        mod.harden_normals = True
        obj.modifiers.new("Planar normals", "WEIGHTED_NORMAL")
    return obj


def skin(name, grid, inside, key, wrap=False, exclude=(), bevel=.13):
    """Thicken a sampled sheet, including the boundaries of all openings."""
    rows, cols = len(grid), len(grid[0])
    n = rows * cols
    vertices = [p for row in grid for p in row] + [p for row in inside for p in row]
    faces = []
    edges = {}
    for j in range(rows - 1):
        for i in range(cols if wrap else cols - 1):
            if (j, i) in exclude:
                continue
            k = (i+1) % cols
            face = (j*cols+i, j*cols+k, (j+1)*cols+k, (j+1)*cols+i)
            faces.extend([face, tuple(v + n for v in reversed(face))])
            for a,b in zip(face, face[1:]+face[:1]):
                edge = tuple(sorted((a,b)))
                edges[edge] = edges.get(edge, 0) + 1
    faces.extend((a,b,b+n,a+n) for (a,b), degree in edges.items() if degree == 1)
    return mesh(name, vertices, faces, key, bevel)


def loops(name, rings, key, bevel=.13):
    n = len(rings[0])
    faces = [tuple(reversed(range(n))), tuple(range(n*(len(rings)-1), n*len(rings)))]
    for j in range(len(rings)-1):
        for i in range(n):
            k = (i+1) % n
            faces.append((j*n+i, j*n+k, (j+1)*n+k, (j+1)*n+i))
    return mesh(name, [p for row in rings for p in row], faces, key, bevel)


def faceplate(name, outline, y, depth, key, bevel=.22, center_relief=0):
    """Front facing solid insert, with optional cut-stone central facets."""
    back = [(x,y+depth,z) for x,z in outline]
    front = [(x,y,z) for x,z in outline]
    if not center_relief:
        return loops(name, [front,back], key, bevel)
    n = len(front)
    center = (sum(p[0] for p in front)/n, y-center_relief, sum(p[2] for p in front)/n)
    faces = [(i,(i+1)%n,2*n) for i in range(n)]
    faces += [(i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n)]
    faces += [tuple(range(n,2*n))]
    return mesh(name, front+back+[center], faces, key, bevel)


def band(name, rings, key, thick=1, cols=48):
    angles = [2*pi*j/cols for j in range(cols)]
    grid = [[(a*sin(t), -b*cos(t), z) for t in angles] for z,a,b in rings]
    inside = [[((a-thick)*sin(t), -(b-thick)*cos(t), z) for t in angles] for z,a,b in rings]
    return skin(name, grid, inside, key, True)


def bead(name, center, scale, key, steps=12, stacks=6):
    # Flattened rivets and stone/moss bosses with a small planar polar facet.
    rings = []
    for j in range(stacks+1):
        a = -pi/2+.08+(pi-.16)*j/stacks
        rings.append([(center[0]+scale[0]*cos(a)*cos(t*2*pi/steps),
                       center[1]+scale[1]*cos(a)*sin(t*2*pi/steps),
                       center[2]+scale[2]*sin(a)) for t in range(steps)])
    return loops(name, rings, key, 0)


def rod(name, p, q, radius, key, sides=8):
    p,q = Vector(p), Vector(q)
    axis = (q-p).normalized()
    u = axis.cross(Vector((0,0,1)) if abs(axis.z)<.9 else Vector((1,0,0))).normalized()
    v = axis.cross(u)
    rings = [[pt + radius*(cos(2*pi*i/sides)*u+sin(2*pi*i/sides)*v)
              for i in range(sides)] for pt in (p,q)]
    return loops(name, rings, key, .05)


def tailored_body(lining, size):
    # Ring levels below the axilla, across the armholes, and over each shoulder.
    sections = [(-5,20.5,14), (0,19,13), (9,17.8,12.6), (19,18.6,13.2),
                (26,20.5,14), (32,21.8,14.7), (43,22,13.1), (49,21.5,11.6),
                (51.4,13.7,10), (51,10.4,8.5)]
    cols=48
    angles=[2*pi*i/cols for i in range(cols)]
    outer=[]
    inner=[]
    exclude=set()
    for j,(z,rx,ry) in enumerate(sections):
        lift = .8 if j>=8 else 0
        outer.append([(size*rx*sin(t),-ry*cos(t),z-lift*cos(t)) for t in angles])
        inner.append([(size*(rx-.65)*sin(t),-(ry-.65)*cos(t),z-lift*cos(t)-(.5 if j>=8 else 0)) for t in angles])
    for j, threshold in [(4,.95),(5,.78),(6,.83)]:
        for i,t in enumerate(angles):
            if abs(sin(t+pi/cols))>threshold:
                exclude.add((j,i))
    skin("Arming_doublet_open_neck_bottom_and_armholes",outer,inner,lining,True,exclude)


def breast(name, key, trim, half_angle, depth, low, high, size, back=False):
    angles=[radians(-half_angle+2*half_angle*i/20) for i in range(21)]
    sign = 1 if back else -1
    rows=[]
    for f in (0,.115,.48,.83,1):
        row=[]
        for a in angles:
            t=abs(a)/radians(half_angle)
            bottom=low+8*t
            top=high+4*t-4*max(0,(t-.76)/.24)
            z=bottom*(1-f)+top*f
            rad=size*(19+2.7*sin(pi*f*.9))
            y=sign*((depth+2.1*sin(pi*f))*cos(a)+1.4*(1-t)**3)
            row.append((rad*sin(a),y,z))
        rows.append(row)
    inside=[[(x*.97,y-sign*1.2,z) for x,y,z in row] for row in rows]
    skin(name,rows,inside,key)
    trimrow=[[(x,y+sign*.25,z+.1) for x,y,z in rows[0]],
             [(x,y+sign*.35,z+1.1) for x,y,z in rows[0]]]
    skin(name+"_bound_edge",trimrow,[[(x,y-sign*.5,z) for x,y,z in r] for r in trimrow],trim)


def forged_plates(item_id, base, trim, size):
    """Individually stamped left/right chest panels, following the curved breast shell."""
    grave=item_id=="GraveGuardArmor"
    low=14 if grave else 9
    def front(x,z):
        # Invert the breast-shell sweep locally to seat each overlapping plate.
        f=.55
        for _ in range(4):
            rad=size*(19+2.7*sin(pi*f*.9))
            a=asin(min(.993,abs(x)/rad))
            t=a/radians(67 if item_id=="WardenPlate" else 61)
            bottom=low+8*t
            top=46+4*t-4*max(0,(t-.76)/.24)
            f=min(1,max(0,(z-bottom)/(top-bottom)))
        return -((15+2.1*sin(pi*f))*cos(a)+1.4*(1-t)**3)
    def plate(name, outline, side, key, rise):
        rim=[(x*side,front(x*side,z)-.42,z) for x,z in outline]
        n=len(rim)
        cx=sum(p[0] for p in rim)/n
        cz=sum(p[2] for p in rim)/n
        pts=rim+[(x,y+.85,z) for x,y,z in rim]+[(cx,front(cx,cz)-rise,cz)]
        faces=[(i,(i+1)%n,2*n) for i in range(n)]
        faces.extend((i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n))
        faces.append(tuple(range(n,2*n)))
        mesh(name,pts,faces,key,.16)
    for s in (-1,1):
        if item_id=="MossGuardArmor":
            plate("Hammered_sandstone_pectoral",[(1.4,43.7),(6.7,46.5),(11.5,45.9),
                  (15.1,43.5),(16.4,38.3),(13.4,35.1),(6.2,31.8),(2.2,34)],s,base,1.9)
            plate("Chipped_side_chest_scale",[(6.4,30.9),(13.1,34.4),(16.7,37.3),(16.3,27.8),
                  (9,22),(6.2,23.4),(3.8,26.1)],s,base,1.4)
            plate("Pointed_stone_abdominal_plate",[(.12,25.3),(4.2,25.3),(8.7,21.3),
                  (7.2,16.2),(.12,11.1)],s,base,1.15)
        elif grave:
            plate("Angled_collar_scute",[(.1,43.9),(8.4,47.1),(14.6,44.5),(16.7,39.1),
                  (9.4,37),(.2,38.4)],s,base,1.2)
            plate("Flexible_oblique_lamella",[(6.8,31),(15.1,35.5),(16.3,30),
                  (13.1,26.8),(9.5,25.5)],s,"iron",1)
        elif item_id=="WardenPlate":
            plate("Cast_iron_pectoral",[(1,45.1),(7,46.7),(13.4,44.9),(17.4,39.8),
                  (16,35.3),(11.7,31.7),(6.2,35.3),(3.4,38.3)],s,base,2.2)
            plate("Side_lock_buttress",[(7.3,28.7),(15.3,34),(17.1,31.2),
                  (15.4,27),(7.6,22.8)],s,trim,1.4)
            for xx,zz in [(13.8,39.5),(15.6,30.4)]:
                bead("Cast_plate_rivet",(s*xx,front(s*xx,zz)-1.5,zz),(.58,.55,.58),trim)
        else:
            plate("Ivory_gorget_wing",[(.5,44.1),(6.2,47.4),(13.4,45.7),(16.7,42),
                  (15.5,37.8),(9.1,34.9),(4.5,38)],s,base,1.85)
            plate("Lateral_cuirass_scale",[(7,31.3),(15.6,36.4),(16.7,32.8),
                  (15.7,27.8),(9.2,22.4),(6.9,24.6)],s,base,1.7)
            if item_id=="CrownGateArmor":
                plate("Royal_lateral_gilt_sash",[(7.3,26),(10.5,29),(15.5,32.4),
                      (16.1,30),(12.6,27),(9.7,23.8)],s,trim,1.9)


def collar(trim, key):
    angles=[-pi+.11 + (2*pi-.22)*i/44 for i in range(45)]
    # t=0 is center back so a gap remains at the front of the throat.
    for name,z1,z2,mat,offset in [("Gorget",49,55,key,0),("Rolled_gorget_lip",54,55.3,trim,.24)]:
        rows=[[( (10.85+offset)*sin(t),(8.65+offset)*cos(t),z+1.6*cos(t)) for t in angles] for z in (z1,z2)]
        skin(name,rows,[[(x*.925,y*.92,z) for x,y,z in r] for r in rows],mat,bevel=.18)


def shoulders(key, trim, size, angular, moss=False):
    cols=12 if angular else 24
    for s in (-1,1):
        center=23*size
        def edge(v,t,radial):
            x=(11.9*size+radial)*sin(v)*cos(t)
            y=(14.7+radial)*sin(v)*sin(t)
            z=(12.3+radial)*cos(v)
            # Sloping away from the neck, lower rim in front of the upper arm.
            return (s*(center+x), y, 41+z-.29*x)
        def panel(name, degrees, radius, mat, thick):
            g=[[edge(radians(v),2*pi*t/cols,radius) for t in range(cols)] for v in degrees]
            h=[[edge(radians(v),2*pi*t/cols,radius-thick) for t in range(cols)] for v in degrees]
            skin(name,g,h,mat,True,bevel=.19)
        panel("Articulated_under_spaulder",[18,40,62,85,102],-1.3,"iron" if not moss else "leather",.8)
        panel("Pauldron_shoulder_shell",[3,18,36,58,78,88],.7,key,1.5)
        panel("Pauldron_binding",[78,84,90],1,trim,.95)
        # Three curved pieces overlap at the radial forge lines of each shoulder.
        for sector,(lo,hi) in enumerate([(-166,-95),(-93,-23),(-21,42)]):
            angles=[radians(lo+(hi-lo)*i/6) for i in range(7)]
            def tile(offset):
                return [[edge(radians(v+.9*sin(t)),t,r+offset)
                         for t in angles] for v,r in ((26,.9),(49,1.4),(70,1.5),(77,1.05))]
            skin("Overlapping_shoulder_scale",tile(.32),tile(-.45),key,bevel=.17)
            if angular and sector<2:
                p=edge(radians(80),angles[3],1.35)
                bead("Shoulder_binding_rivet",p,(.7,.7,.55),trim)
        if not moss and not angular:
            # Raised collar-side flange, the characteristic eave of the sun and royal armor.
            ts=[radians(103+i*145/12) for i in range(13)]
            def flange(d):
                return [[edge(radians(v),t,d+1.7) for t in ts] for v in (42,52,69,78)]
            skin("Collar_side_pauldron_flange",flange(.36),flange(-.65),trim,bevel=.2)
        if moss:
            # Surface-mounted low clumps follow the curvature of the shoulder.
            cluster = [(32,-1.2,2.5),(42,-1.05,3.1),(49,-.88,2.5),(38,-.75,2.3)]
            if s==1:
                cluster=[(36,.2,2.2),(44,.25,1.9)]
            for j,(a,t,r) in enumerate(cluster):
                p=edge(radians(a),t,1.15)
                bead("Moss_cushion",p,(r,r*.75,1.05),"moss_hi" if j==2 else "moss")


def skirt_plate(name, center, span, top, bottom, tip, top_rx, low_rx, key, trim):
    angles=[radians(center-span+2*span*i/12) for i in range(13)]
    def row(f, offset):
        output=[]
        for i,a in enumerate(angles):
            t=abs(i-6)/6
            z=top+(bottom-tip*(1-t)-top)*f
            rx=top_rx*(1-f)+low_rx*f+offset
            ry=14.2+3.4*f+offset
            output.append((rx*sin(a),-ry*cos(a),z))
        return output
    skin(name,[row(t,0) for t in (0,.36,.8,1)],
         [row(t,-1) for t in (0,.36,.8,1)],key)
    skin(name+"_hem",[row(t,.24) for t in (.88,1)],[row(t,-.2) for t in (.88,1)],trim)
    for idx in (0,12):
        near=1 if idx==0 else 11
        sides=[]
        for t in (0,1):
            ring=row(t,.29)
            p,q=Vector(ring[idx]),Vector(ring[near])
            sides.append([p,p.lerp(q,.68)])
        skin(name+"_binding",sides,[[(x*.98,y*.98,z) for x,y,z in r] for r in sides],trim)


def belt(key, trim, size, moss=False):
    band("Load_bearing_waist_belt",[(1,20*size,14.4),(2,20.3*size,14.8),
            (6,19.6*size,14.2),(6.8,19.3*size,14)],key)
    xz=[(-5.7,6.8),(0,4.8),(5.7,6.8),(5.2,2),(0,-1.8),(-5.2,2)]
    faceplate("Forged_belt_clasp",xz,-15.1,1.75,trim,.25,.7)
    if not moss:
        for a in (-145,-114,-70,-37,37,70,114,145):
            t=radians(a)
            bead("Domed_belt_stud",(20.25*size*sin(t),-14.75*cos(t),4.1),(.63,.63,.72),trim)


def diamond(z, y, w, h, frame, key):
    for label,scale,dy,mat,d in [("Diamond_bezel",1,0,frame,.7),("Cut_crystal",.72,-.85,key,1.55)]:
        pts=[(0,z+h*scale), (w*scale,z),(0,z-h*scale),(-w*scale,z)]
        faceplate(label,pts,y+dy,1.45,mat,.14,d)


def sun(z, y, r, small=False):
    pts=[]
    for i in range(16):
        t=pi/2+i*pi/8
        radius=(r*(1 if i%4==0 else .83) if i%2==0 else r*.47)
        pts.append((radius*cos(t),z+radius*sin(t)))
    faceplate("Eight_rayed_chest_setting",pts,y,1.55,"gold",.19,1.05)
    diamond(z,y-1.4,r*.54,r*.62,"palegold","cyan")


def lock(z,y,h):
    # Kept as a physical hole in a cast frame with a recessed mineral plug.
    points=[(-.33,.03),(-.48,.23),(-.4,.53),(0,.72),(.4,.53),(.48,.23),
            (.33,.03),(.50,-.67),(-.50,-.67)]
    hole=[(-.13,.14),(-.25,.3),(-.2,.43),(0,.55),(.2,.43),(.25,.3),
          (.13,.14),(.22,-.47),(-.22,-.47)]
    def ring(data, yy):
        return [(x*h, yy,z+k*h) for x,k in data]
    a,b=ring(points,y),ring(hole,y)
    skin("Cast_keyhole_frame",[a,b],[ring(points,y+1.7),ring(hole,y+1.7)],"gold",True,bevel=.24)
    faceplate("Inset_lock_crystal",[(x*h,z+k*h) for x,k in hole],y+1.12,1.5,"cyan",.12,.40)


def arc_segment(name, r, inner, cx_y, cz, start, end, key, width):
    verts=[]
    faces=[]
    count=max(3,round(abs(end-start)/6))
    for i in range(count+1):
        t=radians(start+(end-start)*i/count)
        for radius, yy in ((r,cx_y-width/2),(inner,cx_y-width/2),(inner,cx_y+width/2),(r,cx_y+width/2)):
            verts.append((radius*cos(t),yy,cz+radius*sin(t)))
    for j in range(count):
        for k in range(4):
            faces.append((4*j+k,4*j+(k+1)%4,4*(j+1)+(k+1)%4,4*(j+1)+k))
    faces.extend([(0,1,2,3),tuple(range(4*count,4*count+4))])
    mesh(name,verts,faces,key,.2)


def back_ornament(royal):
    # A steel mounting plate and stanchions transfer the arch weight into the back.
    for s in (-1,1):
        rod("Back_yoke_brace",(s*10,10.6,33),(s*17.6,13,49),1.3,"edge")
        bead("Back_yoke_pin",(s*10,12.6,34),(1.7,1.0,1.7),"gold")
    if not royal:
        for i in range(8):
            arc_segment("Solar_wheel_stone_segment",19,15,13,47,.6+i*22.5,22.2+i*22.5,"slate",3.9)
        arc_segment("Bronze_back_wheel_rim",20.2,18.6,13,47,-4,184,"gold",4.55)
        for a in (0,45,90,135,180):
            arc_segment("Back_wheel_hour_marker",24.2,18,13,47,a-4.7,a+4.7,"palegold",5.15)
        return
    for s in (-1,1):
        x=s*17.6
        def oct_ring(z,w,d,dt=0):
            c=.55
            return [(x+dx,13+dy+dt,z) for dx,dy in [(-w+c,-d),(w-c,-d),(w,-d+c),(w,d-c),
                          (w-c,d),(-w+c,d),(-w,d-c),(-w,-d+c)]]
        loops("Arch_stepped_pier",[oct_ring(45.3,3.8,3.5),oct_ring(47.2,4.2,3.7),
              oct_ring(50,3.1,3.1),oct_ring(63,2.45,2.6)],"ivory",.26)
        for z,w in [(49,3.9),(51,3.4),(61,3.45),(63,3.85)]:
            loops("Pier_impost",[oct_ring(z,w,3.45),oct_ring(z+.75,w+.2,3.6),
                                oct_ring(z+1.05,w,3.45)],"palegold",.12)
        loops("Pier_broken_crown",[oct_ring(64,2.55,2.75),oct_ring(65.3,2.3,2.6),
                                   [(px+s*1.4,py,pz) for px,py,pz in oct_ring(69.1,.5,.67)]],"marble",.17)
        pts=[(x-1.05,52.3),(x+1.05,52.3),(x+1.05,58.7),(x,59.9),(x-1.05,58.7)]
        faceplate("Tower_lancet",pts,9.75,1,"gold",.07)
        faceplate("Tower_mineral_glass",[(x+(a-x)*.57,56+(b-56)*.8) for a,b in pts],9.58,.4,"cyan",.05)
    for j in range(9):
        arc_segment("Royal_arch_voussoir",18.1,14.9,13,54,10+j*160/9+.25,10+(j+1)*160/9-.3,
                    "marble" if j%3 else "ivory",4.9)
    arc_segment("Royal_arch_intrados",15.2,14.55,13,54,9,171,"palegold",5.2)
    faceplate("Pointed_keystone",[(-4.5,71.6),(-2.3,74),(0,76.5),(2.3,74),(4.5,71.6),
                                (2.6,69.4),(0,66.2),(-2.6,69.4)],9.5,6,"palegold",.2,.7)


def build(item_id):
    if item_id not in ITEMS:
        raise KeyError(item_id)
    moss=item_id=="MossGuardArmor"
    grave=item_id=="GraveGuardArmor"
    solar=item_id=="SolarArmor"
    warden=item_id=="WardenPlate"
    royal=item_id=="CrownGateArmor"
    size=.95 if grave else 1.09 if warden else 1
    base=("sand" if moss else "slate" if grave else "ivory" if solar else
          "steel" if warden else "marble")
    trim="edge" if moss or grave or warden else "palegold"
    lining="leather" if moss else "linen"
    tailored_body(lining,size)
    collar(trim,"leather" if moss else base)
    shoulders(base,trim,size,warden or grave,moss)
    breast("Raised_front_cuirass",base,trim,67 if warden else 61,15,
           9 if not grave else 14,46,size)
    breast("Rear_spine_plate",base,trim,64,13.3,13,46,size,True)
    forged_plates(item_id,base,trim,size)
    belt(lining if moss else trim,base if moss or grave else "gold",size,moss)
    if moss:
        diamond(32,-19.6,5.3,6.3,"edge","cyan")
        for j in range(5):
            for s in (-1,1):
                x=s*(15.1+j*.18)
                rod("Waxed_lacing",(x,-8.3,6.5+2.9*j),(x+s*.85,-7.8,7.1+2.9*j),.26,"thread",6)
        skirt_plate("Single_stone_belt_apron",0,27,6,-3,3,19,20,"sand","edge")
    elif grave:
        frame=[(-5.3,34.8),(-4.5,36.3),(4.5,36.3),(5.3,34.8),(4.5,33.3),(-4.5,33.3)]
        faceplate("Slit_frame",frame,-19.5,1.15,"edge",.18)
        faceplate("Horizontal_azure_lens",[(x*.77,34.8+(z-34.8)*.54) for x,z in frame],
                  -19.8,.6,"cyan",.12)
        for s in (-1,1):
            skirt_plate("Split_long_lamellar_tasset",s*44,24,3,-12,4.5,19,25,"slate","edge")
        skirt_plate("Front_overlap",0,17,3,-7,1.8,18,20,"iron","slate")
    elif solar:
        sun(32,-19.5,12.4)
        back_ornament(False)
    elif warden:
        lock(28.8,-20.2,14.7)
        for z in (9.4,13):
            skirt_plate("Abdominal_overlapping_lame",0,40,z,z-3.2,3,20.1,20.6,"iron","steel")
    else:
        sun(36,-19.7,8.9)
        lock(21,-19.2,8.3)
        back_ornament(True)
    if solar or warden or royal:
        for s in (-1,1):
            skirt_plate("Flared_hip_plate",s*56,31,3,-8 if warden else -9,1.8,
                        20*size,25*size,base,trim)
        skirt_plate("Center_pointed_tabard",0,20,3,-6 if warden else -12,
                    2.8 if warden else 5.3,19,20.8,"iron" if warden else "ivory",trim)
    if not moss:
        for a in (112,157,203,248):
            skirt_plate("Suspended_rear_lame",a,19,2,-7,1.5,19.6*size,23.2*size,base,trim)
