"""Region relics and camp supplies from the v05 concept boards (design units: cm)."""
from math import cos, sin, pi, radians

import bpy
import bmesh
from mathutils import Vector


ITEMS = {
    "GroveWhistle": "林庭巡哨", "SolarGauge": "日环校准尺", "BayFloat": "月湾水位浮标",
    "SailTaxStamp": "赤帆税印", "RoseGlass": "玫瑰窗嵌片", "AcademyAstrolabe": "学宫测星盘",
    "CellTag": "囚室号牌", "RitualPhaseWedge": "仪式定相楔", "CisternFilter": "蓄水洞滤芯",
    "SarcophagusClasp": "王棺封扣", "OssuaryPlaque": "埋骨铭片", "VerdictSeal": "审判双面印",
    "WinchPawl": "绞盘棘爪", "Gold": "遗迹金币", "Credits": "营地委托币",
    "TrailChalk": "探路粉笔", "PatrolLampOil": "巡灯油罐",
}

# sRGB swatches sampled by eye from the v05 painted material palette.
SWATCHES = {
    "Sandstone": ("d0b998", 0, .75), "Bone": ("e4d5b9", 0, .68),
    "Lead": ("554f4d", .48, .62), "Iron": ("666164", .52, .56),
    "Silver": ("b1adaf", .55, .48), "Nickel": ("cbc6be", .63, .42),
    "Brass": ("b48d52", .54, .46), "Gold": ("d5a349", .62, .43),
    "Ochre": ("b88d52", 0, .72), "Clay": ("c89a58", 0, .58),
    "Wood": ("ae8a60", 0, .69), "Endgrain": ("806042", 0, .79),
    "Leather": ("895c49", 0, .73), "Cord": ("c3a780", 0, .9),
    "Olive": ("84834a", 0, .8), "Paper": ("c4ab82", 0, .83),
    "Glaze": ("527d9d", .1, .35), "Chalk": ("e4d8cc", 0, .92),
    "Red": ("b65f4c", 0, .78), "Violet": ("946a9d", .08, .43),
    "BlueGlass": ("4b73ab", .14, .27), "IndigoGlass": ("555eae", .12, .29),
    "AmberGlass": ("e2a14c", .12, .28), "Deep": ("372f2b", .12, .85),
}


def material(key):
    name = "Region / " + key
    mat = bpy.data.materials.get(name)
    if mat:
        return mat
    hex_value, metal, rough = SWATCHES[key]
    rgb = [int(hex_value[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    rgba = [((v + .055) / 1.055) ** 2.4 if v > .04045 else v / 12.92 for v in rgb] + [1]
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = rgba
    mat.metallic = metal
    mat.roughness = rough
    mat.use_nodes = True
    shader = mat.node_tree.nodes.get("Principled BSDF")
    shader.inputs["Base Color"].default_value = rgba
    shader.inputs["Roughness"].default_value = rough
    shader.inputs["Metallic"].default_value = metal
    return mat


def mesh(name, coords, faces, color, bevel=0):
    data = bpy.data.meshes.new(name)
    data.from_pydata([tuple(v * .01 for v in p) for p in coords], [], faces)
    data.update()
    bm = bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(data)
    bm.free()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    data.materials.append(material(color))
    if bevel:
        edge = obj.modifiers.new("Worn edge", 'BEVEL')
        edge.width = bevel * .01
        edge.segments = 3
        edge.limit_method = 'ANGLE'
        edge.angle_limit = radians(25)
        edge.harden_normals = True
        normal = obj.modifiers.new("Face normals", 'WEIGHTED_NORMAL')
        normal.keep_sharp = True
    return obj


def loft(name, loops, color, bevel=0, closed=False):
    n = len(loops[0])
    faces = []
    for row in range(len(loops) if closed else len(loops)-1):
        left = row*n
        right = ((row+1) % len(loops))*n
        faces.extend((left+j, left+(j+1)%n, right+(j+1)%n, right+j) for j in range(n))
    if not closed:
        faces += [tuple(reversed(range(n))), tuple(range((len(loops)-1)*n, len(loops)*n))]
    return mesh(name, [p for loop in loops for p in loop], faces, color, bevel)


def panel(name, xz, y, thick, color, bevel=.07):
    return loft(name, [[(x, depth, z) for x, z in xz] for depth in (y-thick/2, y+thick/2)], color, bevel)


def box(name, center, dims, color, bevel=.06):
    x,y,z = center
    a,b,c = [v/2 for v in dims]
    return panel(name, [(x-a,z-c),(x+a,z-c),(x+a,z+c),(x-a,z+c)],y,2*b,color,bevel)


def lathe(name, x, y, rz, color, sides=36, bevel=.05):
    return loft(name, [[(x+r*cos(2*pi*i/sides), y+r*sin(2*pi*i/sides), z) for i in range(sides)] for r,z in rz],color,bevel)


def rod(name, a, b, r, color, n=20, bevel=.035, end=None):
    a,b=Vector(a), Vector(b)
    tangent=(b-a).normalized()
    guide=Vector((0,1,0)) if abs(tangent.y)<.85 else Vector((1,0,0))
    u=tangent.cross(guide).normalized()
    v=tangent.cross(u)
    return loft(name,[[p+radius*(u*cos(2*pi*k/n)+v*sin(2*pi*k/n)) for k in range(n)] for p,radius in ((a,r),(b,r if end is None else end))],color,bevel)


def tube(name, pts, radius, color, closed=False, sides=10):
    pts=[Vector(p) for p in pts]
    loops=[]
    for i,p in enumerate(pts):
        before=pts[(i-1)%len(pts)] if closed or i else p
        after=pts[(i+1)%len(pts)] if closed or i+1<len(pts) else p
        tangent=(after-before).normalized()
        guide=Vector((0,1,0)) if abs(tangent.y)<.9 else Vector((1,0,0))
        u=tangent.cross(guide).normalized()
        v=tangent.cross(u)
        loops.append([p+radius*(u*cos(2*pi*k/sides)+v*sin(2*pi*k/sides)) for k in range(sides)])
    return loft(name,loops,color,0,closed)


def arc(name,x,z,inner,outer,a,b,y,depth,color):
    n=max(5,round(abs(b-a)/5))
    loops=[]
    for i in range(n+1):
        t=radians(a+(b-a)*i/n)
        loops.append([(x+r*cos(t), y+dy, z+r*sin(t)) for r,dy in ((inner,-depth/2),(outer,-depth/2),(outer,depth/2),(inner,depth/2))])
    if abs(b-a)>=359.999:
        return loft(name,loops[:-1],color,.05,True)
    return loft(name,loops,color,.07)


def bore(target, cutter):
    for mod in list(target.modifiers):
        bpy.context.view_layer.objects.active=target
        bpy.ops.object.modifier_apply(modifier=mod.name)
    mod=target.modifiers.new("Cut opening", 'BOOLEAN')
    mod.operation='DIFFERENCE'
    mod.solver='EXACT'
    mod.object=cutter
    bpy.context.view_layer.objects.active=target
    bpy.ops.object.modifier_apply(modifier=mod.name)
    old=cutter.data
    bpy.data.objects.remove(cutter, do_unlink=True)
    if not old.users:
        bpy.data.meshes.remove(old)


def rope(name, route, radius, color, twist_count=6, closed=False):
    # An actual pair of twisted strands, so the braid reads from the back as well.
    line=[Vector(p) for p in route]
    segs=len(line) if closed else len(line)-1
    pts=[]
    for k in range(segs):
        a,b=line[k],line[(k+1)%len(line)]
        pts.extend(a.lerp(b,j/5) for j in range(5))
    if not closed:
        pts.append(line[-1])
    for phase in (0,pi):
        strand=[]
        for i,p in enumerate(pts):
            tang=(pts[(i+1)%len(pts)]-pts[(i-1)%len(pts)]).normalized() if closed or 0<i<len(pts)-1 else (pts[min(i+1,len(pts)-1)]-pts[max(0,i-1)]).normalized()
            v=tang.cross(Vector((0,1,0))).normalized()
            u=v.cross(tang).normalized()
            t=2*pi*twist_count*i/(len(pts) if closed else len(pts)-1)+phase
            strand.append(p+radius*.45*(v*cos(t)+u*sin(t)))
        tube(name, strand,radius*.60,color,closed,8)


def whistle():
    # The flattened mouth points forward; the central chamber swells round the
    # windway and curves back to the lanyard. A drilled slot follows that bend.
    octagon=[(-.79,-1),(.79,-1),(1,-.72),(1,.72),(.79,1),(-.79,1),(-1,.72),(-1,-.72)]
    sections=[(.21,1.22,.71,-1.68),(.58,1.29,.76,-1.57),(2.37,1.53,.93,-1.07),
              (3.69,1.64,1.04,-.73),(4.94,1.77,1.18,-.31),(5.71,2.00,1.50,-.02),
              (6.93,2.02,1.47,.09),(7.72,1.75,1.28,.14),(8.08,1.22,.92,.13)]
    def sectional(table):
        return [[(sx*x,cy+sy*y,z) for x,y in octagon] for z,sx,sy,cy in table]
    body=loft("Carved whistle body",sectional(sections),"Wood",.135)
    windway=[(-.30,.90,.37,-1.79),(.57,.93,.36,-1.55),(2.37,.92,.37,-1.07),
             (3.69,.80,.35,-.73),(5.01,.72,.36,-.31),(5.69,.67,.32,-.16)]
    bore(body,loft("Bent windway",sectional(windway),"Wood"))
    bore(body,box("Labium tool",(0,-.73,4.95),(1.28,1.6,1.48),"Wood",0))
    arc("Wood lanyard eye",0,8.55,.52,.95,0,360,0,1,"Wood")
    arc("Brass split ring",.55,9.05,.60,.89,0,360,-.5,.43,"Brass")
    rope("Twisted olive wrist loop",[(.9,-.6,9.2),(2,-.7,9.55),(3.25,-.6,9.1),(4,-.5,8.0),(4.6,-.4,6.1),(4.9,-.32,4.4),(4.55,-.25,3.7),(3.9,-.22,3.92),(3.6,-.27,4.9),(3.2,-.37,6.9),(2.65,-.48,8.3),(1.45,-.57,8.6)],.37,"Olive",9,True)
    rod("Cord sleeve",(2.9,-.44,7.7),(3.16,-.43,7.0),.49,"Sandstone")


def gauge():
    arc("Graduated brass semicircle",0,4.9,9.1,11.5,0,180,0,1.65,"Brass")
    for side in (-1,1):
        panel("Stone stop",[(side*8.9,4.9),(side*11.8,4.9),(side*12.7,1.4),(side*12,.55),(side*9.85,.85),(side*8.55,1.7)],0,2.65,"Sandstone",.24)
        box("Socket ferrule",(10.35*side,0,4.95),(3.25,2.17,.93),"Brass",.14)
    for angle in (28,59,90,121,152):
        t=radians(angle)
        # Rectangular radial inset rather than cylindrical ticks.
        pts=[((10.36+dr)*cos(t)-dw*sin(t),4.9+(10.36+dr)*sin(t)+dw*cos(t)) for dr,dw in ((-.8,-.21),(.8,-.21),(.8,.21),(-.8,.21))]
        panel("Ivory graduation",pts,-.89,.21,"Bone",.07)


def bay_float():
    lathe("Bottom plummet",0,0,[(1.1,.2),(1.75,1.15),(1.7,1.85),(.86,3.15)],"Iron",8,.11)
    arc("Plummet link",0,3.67,.43,.67,0,360,0,.44,"Brass")
    lathe("Lower stem",0,0,[(.38,4.15),(.56,4.4),(.56,4.9),(1.18,5),(1.18,5.65)],"Brass")
    lathe("Weighted float lower shell",0,0,[(1,5.45),(2.7,5.73),(3.95,6.7),(4.45,7.85),(4.50,8.65)],"Ochre")
    lathe("Pale upper shell",0,0,[(4.50,8.63),(4.44,9.47),(3.91,10.7),(2.95,11.38),(1.3,11.78)],"Bone")
    lathe("Stem washer",0,0,[(1.48,11.65),(1.5,12.25),(1.35,12.44)],"Brass")
    lathe("Glazed measuring stem",0,0,[(.84,12.3),(.84,18.05)],"Glaze",14)
    for z in (14.06,16.09,17.99):
        lathe("Ivory gauge mark",0,0,[(.91,z),(.91,z+.37)],"Bone",20)


def tax_stamp():
    box("Stamp bed",(0,0,.65),(7,5.6,1.25),"Brass",.43)
    box("Recessed printing field",(0,0,.10),(6.03,4.6,.22),"Endgrain",.29)
    # Face is on the underside of the stamp. The relief repeats the carved handle.
    forms=[[(-1.4,-.65),(-.95,.25),(-.25,1.45),(-.2,-.53)],[(0,-.53),(.17,1.15),(1.25,-.53)],[(-1.65,-.74),(1.56,-.74),(.87,-1.15),(-.78,-1.15)]]
    for face in forms:
        loft("Sail impression", [[(x,y,z) for x,y in face] for z in (-.09,.05)],"Brass",.04)
    lathe("Turned wooden neck",0,0,[(1.48,1.2),(1.25,1.65),(1.00,2.10),(.93,3.45),(1.15,3.71)],"Wood")
    lathe("Handle collar",0,0,[(1.28,3.45),(1.39,3.68),(1.37,4.1)],"Brass")
    panel("Tall red sail",[(-3.15,3.96),(-2.72,5.05),(-1.8,6.42),(-.53,7.87),(.64,8.53),(1.2,8.58),(.83,7.7),(.18,6.1),(-.12,4.05)],0,1.84,"Red",.18)
    panel("Short red sail",[(.05,4.05),(.36,5.62),(1.07,7.14),(1.55,7.76),(2.07,6.73),(2.95,4.4),(2.78,4.03)],0,1.73,"Red",.16)


def rose_glass():
    # Each pane has its own thick lead came, faithfully bracketing its glass on both faces.
    petals=[
        ([(-4.5,1.12),(-6.25,3.4),(-6.77,4.65),(-6.29,5.87),(-5.37,6.43),(-4.51,6.46),(-3.72,5.98),(-3.23,5.25),(-1.71,1.97)],"BlueGlass"),
        ([(-1.71,1.97),(-3.23,5.25),(-3.72,6.75),(-3.8,8.64),(-3.38,10.05),(-2.61,11.13),(-1.44,11.66),(-.31,11.29),(.64,10.31),(1.16,8.92),(1.19,7.61),(.14,2.12)],"IndigoGlass"),
        ([(.14,2.12),(1.19,7.61),(1.95,8.31),(3.04,8.57),(4.07,8.07),(4.98,6.89),(5.13,5.84),(4.16,4.81),(2.62,3.18),(1.64,1.7)],"AmberGlass")]
    for path,color in petals:
        # Rounded trefoil lobes with deep H-section cames. The uninterrupted
        # glass runs into the inner channel, and is visible on either face.
        smooth=[]
        for i,(ax,az) in enumerate(path):
            bx,bz=path[(i+1)%len(path)]
            smooth.extend(((ax*.84+bx*.16,az*.84+bz*.16),(ax*.16+bx*.84,az*.16+bz*.84)))
        cx=sum(x for x,z in smooth)/len(smooth); cz=sum(z for x,z in smooth)/len(smooth)
        inner=[(cx+(x-cx)*.806,cz+(z-cz)*.874) for x,z in smooth]
        outer=[(cx+(x-cx)*1.067,cz+(z-cz)*1.027) for x,z in smooth]
        rim=[[(x,depth,z) for x,z in shape] for depth,shape in ((-.62,outer),(-.62,inner),(.62,inner),(.62,outer))]
        loft("Cast lead petal channel",rim,"Lead",.10,True)
        pane=[(cx+(x-cx)*1.026,cz+(z-cz)*1.021) for x,z in inner]
        panel("Recessed stained glass",pane,0,.54,color,.07)
    tube("Outer broken sill",[(-4.63,0,1.13),(-3.4,0,1.66),(-1.8,0,2.0),(-.2,0,2.16),(1.65,0,1.73)],.54,"Lead",False,10)


def astrolabe():
    arc("Outer scale",0,8.4,6.72,7.84,0,360,0,1.05,"Brass")
    arc("Inner scale",0,8.4,3.76,4.07,0,360,0,.63,"Brass")
    for angle in (0,45,90,135,180,225,270,315):
        t=radians(angle)
        if angle%90==0:
            radial_tip=7.26
            width=.25
        else:
            radial_tip=6.92
            width=.13
        pts=[(dr*cos(t)-dw*sin(t),8.4+dr*sin(t)+dw*cos(t)) for dr,dw in ((.9,-width),(radial_tip,-width),(radial_tip,width),(.9,width))]
        panel("Radial bar",pts,.09,.48,"Brass",.06)
        if angle%90==0:
            pts=[(dr*cos(t)-dw*sin(t),8.4+dr*sin(t)+dw*cos(t)) for dr,dw in ((6.68,-.70),(7.86,-.60),(7.86,.60),(6.68,.70))]
            panel("Index block",pts,-.18,1.02,"Brass",.12)
    rod("Pivot bed",(0,-.52,8.4),(0,.63,8.4),1.65,"Brass")
    panel("Moveable sight arm",[(-.74,8.31),(-.55,7.83),(.19,7.57),(.72,7.91),(5.28,14.49),(4.46,14.11),(.17,9.22)],-.82,.43,"Gold",.10)
    rod("Pivot rivet",(0,-1.35,8.4),(0,-.88,8.4),.49,"Brass")
    arc("Suspension ring",0,17.16,.95,1.38,0,360,0,.62,"Brass")


def cell_tag():
    plate=panel("Notched iron billet",[(-4.57,.65),(-3.32,.12),(2.18,.26),(3.76,1.4),(4.2,3.2),(3.59,5.0),(2.22,6.02),(1.38,5.75),(-3.4,4.58),(-4.62,3.36)],0,.73,"Iron",.18)
    bore(plate,rod("Drill",(2.18,-1.2,4.57),(2.18,1.2,4.57),.69,"Iron",32,0))
    for shift in (-1.13,-.18,.76):
        bore(plate,rod("Carved tally",(shift-.6,-.39,1.20),(shift-.95,-.39,3.48),.082,"Iron",8,0))
    bore(plate,rod("Tally slash",(-2.65,-.39,1.55),(1.05,-.39,3.24),.084,"Iron",8,0))
    # Feed one continuous loop through the plate thickness and around its rim.
    tube("Cord hitch through eye",[(2.18,-.50,4.76),(2.18,.53,4.76),(2.36,.60,5.55),(2.58,.45,6.16),(2.73,-.13,6.30),(2.61,-.62,6.02),(2.31,-.61,5.41)],.23,"Cord",True,12)
    rope("Braided prison cord",[(2.61,-.49,5.86),(2.8,-.5,6.52),(3.48,-.4,7.23),(4.4,-.2,7.37),(5.28,.12,6.77),(5.83,.28,5.79),(5.82,.2,4.82),(5.50,.02,4.3)],.27,"Cord",5)
    rod("Wrapped tail knot",(5.78,.19,5.16),(5.83,.17,4.87),.33,"Cord",12)
    rod("Short return tail",(5.82,.22,5.10),(6.10,.19,4.32),.15,"Cord",10)


def phase_wedge():
    panel("Stepped violet keystone",[(-5.5,.35),(5.36,.35),(5.36,2.33),(4.51,2.34),(4.51,4.0),(5.38,4.0),(5.35,6.42),(3.03,6.60),(2.26,5.31),(.42,5.26),(-.42,3.87),(-2.27,3.71),(-4.82,1.10)],0,3.6,"Violet",.15)
    panel("Stone wear shoe",[(-5.78,.14),(-3.68,.14),(-3.55,1.1),(-4.9,1.37),(-5.64,.99)],0,3.91,"Sandstone",.11)


def cistern_filter():
    center=4.12
    # Four columns of staggered real apertures in a ceramic sleeve. The front/back
    # surface and the short aperture walls form closed, manifold geometry.
    nrow,ncol=4,10
    vertices=[]
    quads=[]
    cache={}
    def vert(x,t,r):
        xyz=(x,r*cos(t),center+r*sin(t))
        key=tuple(round(v,6) for v in xyz)
        if key not in cache:
            cache[key]=len(vertices)
            vertices.append(xyz)
        return cache[key]
    for row in range(nrow):
        for col in range(ncol):
            xc=-5.2+(row+.5)*2.6
            theta=(col+.5)*2*pi/ncol
            loops=[]
            for boundary,r in ((True,3.55),(False,3.55),(False,2.88),(True,2.88)):
                ring=[]
                for i in range(16):
                    phase=i*2*pi/16
                    a,b=cos(phase),sin(phase)
                    square=max(abs(a),abs(b))
                    dx=1.3*a/square if boundary else .52*a
                    dt=pi/ncol*b/square if boundary else .52*b/3.55
                    ring.append(vert(xc+dx,theta+dt,r))
                loops.append(ring)
            for a,b in zip(loops[:-1],loops[1:]):
                quads.extend((a[i],a[(i+1)%16],b[(i+1)%16],b[i]) for i in range(16))
            for i in range(16):
                j=(i+1)%16
                a,b=loops[0][i],loops[0][j]
                if abs(abs(vertices[a][0])-5.2)<1e-5 and abs(vertices[a][0]-vertices[b][0])<1e-6:
                    quads.append((a,b,loops[-1][j],loops[-1][i]))
    mesh("Pierced terracotta barrel",vertices,quads,"Clay",.025)
    for side in (-1,1):
        band_loops=[[(side*x,r*cos(2*pi*j/36),center+r*sin(2*pi*j/36)) for j in range(36)] for x,r in ((5.03,4.03),(5.94,4.03),(5.94,3.22),(5.03,3.22))]
        loft("Hollow iron filter band",band_loops,"Iron",.115,True)
        cap=rod("Perforated ceramic end",(side*5.69,0,center),(side*6.65,0,center),3.43,"Clay",32,.09)
        for y,z in ((-1.2,-1.05),(1.2,-1.05),(-1.2,1.05),(1.2,1.05)):
            bore(cap,rod("Vent cutter",(side*4.64,y,center+z),(side*7,y,center+z),.67,"Clay",20,0))


def sarcophagus():
    left=[(-6.55,1.68),(-5.05,.48),(-1.28,.15),(-.33,.67),(-.37,3.01),(-.05,4.3),(-.54,5.8),(-.1,8.37),(-1.77,8.66),(-3.48,7.94),(-5.72,7.35),(-6.83,5.46)]
    right=[(.02,.53),(1.31,.25),(3.24,.71),(4.51,.66),(6.96,2.22),(6.39,4.09),(6.85,6.05),(5.74,7.69),(2.36,8.46),(.65,8.27),(.03,6.18),(.41,4.57),(.08,3.65)]
    panel("Broken coffin wall, left",left,.28,1.55,"Sandstone",.19)
    panel("Broken coffin wall, right",right,.30,1.56,"Bone",.17)
    for side in (-1,1):
        leaf=[(side*x,z) for x,z in ((.69,2.46),(3.59,2.46),(5.13,3.71),(5.16,5.21),(3.66,6.41),(.71,6.41))]
        panel("Brass hinge leaf",leaf,-.65,.71,"Brass",.15)
        for a in (12,42,70):
            t=radians(a)
            pts=[(side*(.74+dr*cos(t)-dw*sin(t)),2.74+dr*sin(t)+dw*cos(t)) for dr,dw in ((1.55,-.10),(2.60,-.15),(2.65,.13),(1.54,.10))]
            panel("Sunray engraving",pts,-1.055,.12,"Gold",.025)
        arc("Horizon half-sun",side*.77,2.68,.03,1.11,0 if side>0 else 3,90 if side>0 else 177,-1.04,.14,"Gold")
    for z in (2.38,3.85,5.28):
        lathe("Hinge knuckle",0,-.97,[(.49,z),(.57,z+.13),(.57,z+1.25),(.50,z+1.39)],"Brass",20,.05)
    lathe("Bronze hinge pin",0,-.97,[(.60,2.23),(.60,2.45),(.24,2.50),(.24,6.68),(.61,6.72),(.61,6.97)],"Gold",24,.045)


def ossuary():
    outline=[(-4.68,.43),(-3.72,.17),(1.86,.25),(2.23,.68),(2.99,.28),(3.57,1.12),(4.62,1.86),(4.58,4.69),(4.19,4.96),(4.56,5.15),(4.53,6.54),(4.36,7.48),(3.42,9.07),(1.87,10.36),(.42,10.86),(-1.14,10.69),(-2.88,9.77),(-4.04,8.41),(-4.91,6.53),(-4.43,5.81),(-4.94,5.12),(-4.94,1.12)]
    plaque=panel("Arched bone tablet",outline,0,1.55,"Bone",.16)
    paths=[[(-3.46,6.84),(-2.40,7.82),(-1.1,8.32),(.47,8.43),(1.97,8.05),(3.26,7.18)],
           [(-2.99,2.0),(2.47,2.0)],[(-.38,2.02),(-.38,5.85),(-1.18,6.78),(-2.13,7.02)],
           [(.32,2.02),(.32,5.83),(1.04,6.60),(1.99,6.95)],[(-.44,4.32),(-1.42,5.53),(-2.34,5.64)],
           [(.29,4.42),(1.19,5.45),(2.18,5.59)]]
    for pts in paths:
        bore(plaque,tube("Inscription chisel",[(x,-.78,z) for x,z in pts],.19,"Bone",False,10))
    for path in [[(-4.82,-.89,5.83),(-4.12,-.74,5.65),(-3.27,-.73,5.09)],
                 [(4.56,-.82,5.06),(3.82,-.73,4.73),(3.14,-.72,4.37)],
                 [(2.22,-.78,.72),(1.84,-.72,1.05),(1.57,-.72,1.22)]]:
        bore(plaque,tube("Hairline stone break",path,.077,"Bone",False,6))
    loops=[[(r*cos(2*pi*i/28),depth,9.44+r*sin(2*pi*i/28)) for i in range(28)] for depth,r in ((-.61,.61),(-.82,.82),(-1.05,.77),(-1.24,.62),(-1.40,.38),(-1.45,.12))]
    loft("Domed memorial stud",loops,"Brass",.035)
    rod("Mounting pin",(.0,-.68,9.44),(.0,1.08,9.44),.36,"Brass",24,.06)


def verdict_seal():
    rod("Turned seal handle",(-3.03,0,2.94),(3.03,0,2.94),1.28,"Wood",28,.1)
    rod("Russet leather wrap",(-2.77,0,2.94),(2.76,0,2.94),1.43,"Leather",28,.13)
    tube("Raised leather seam",[(-2.71+5.40*i/96,1.41*cos(5*pi*i/96),2.94+1.41*sin(5*pi*i/96)) for i in range(97)],.062,"Endgrain",False,8)
    for side in (-1,1):
        rod("Flared brass collar",(side*2.64,0,2.94),(side*3.33,0,2.94),1.58,"Brass",28,.10,1.78)
    rod("Round acquittal die",(-3.26,0,2.94),(-4.43,0,2.94),2.83,"Brass",40,.15)
    box("Square conviction die",(3.80,0,2.94),(1.16,5.28,5.34),"Iron",.38)
    # A different stamp relief on the two opposite working faces.
    tube("Judicial balance rim",[(-4.46,1.97*cos(t*2*pi/40),2.94+1.97*sin(t*2*pi/40)) for t in range(40)],.085,"Gold",True)
    for yz in [[(-1.30,.42),(1.30,.42)],[(0,.98),(0,-.88)],[(-.78,-.88),(.78,-.88)]]:
        tube("Acquittal die marking",[(-4.49,y,2.94+z) for y,z in yz],.10,"Gold")
    for y in (-.72,.72):
        tube("Barred verdict",[(4.42,y,1.60),(4.42,y,4.18)],.12,"Silver")


def winch_pawl():
    path=[(-6.48,.2),(-4.71,.2),(-3.9,.68),(-3.1,2.89),(-2.55,3.29),(.58,3.36),(2.92,3.50),(4.41,4.04),(5.59,5.22),(6.06,6.66),(5.83,8.04),(5.05,9.22),(3.85,9.87),(2.46,9.92),(1.17,9.38),(.21,8.4),(-.95,6.67),(-3.52,6.20),(-4.56,5.72),(-5.21,4.73),(-5.52,3.14),(-5.72,2.0),(-6.49,1.67)]
    pawl=panel("Offset forged pawl",path,0,2.35,"Iron",.24)
    bore(pawl,rod("Axle drill",(3.01,-2.35,6.80),(3.01,2.35,6.80),1.3,"Iron",40,0))
    for y in (-1.19,1.19):
        arc("Brass axle bushing",3.01,6.80,1.29,2.06,0,360,y,.52,"Brass")
    rod("Cross rivet",(-.47,-1.38,4.98),(-.47,1.38,4.98),.53,"Brass",24,.10)
    panel("Hardened tooth shoe",[(-6.5,.23),(-4.97,.23),(-4.92,.7),(-5.6,.78),(-5.62,1.68),(-6.51,1.61)],0,2.45,"Brass",.10)


def gold_coins():
    from mathutils import Matrix
    # Two level coins share a stack. The obverse of the third leans toward the
    # player from the outside of the stack; its edge meets the same floor.
    for idx,(cx,cy,cz,angle) in enumerate(((.77,.59,.35,-90),(1.35,.97,1.05,-90),(-1.54,-1.87,1.72,-35))):
        objects_before=set(bpy.context.collection.objects)
        rod("Struck gold",(0,-.20,0),(0,.20,0),1.87,"Gold",36,.07)
        for sign in (-1,1):
            arc("Coin lip",0,0,1.55,1.78,0,360,.22*sign,.12,"Gold")
            rod("Solar boss",(0,.22*sign,0),(0,.35*sign,0),.50,"Gold",24,.045)
            for i in range(8):
                a=i*pi/4
                pts=[(r*cos(a)-w*sin(a),r*sin(a)+w*cos(a)) for r,w in ((.54,-.16),(1.34,0),(.54,.16))]
                panel("Minted sun ray",pts,sign*.255,.10,"Gold",.032)
        transform=Matrix.Translation(Vector((cx*.01,cy*.01,cz*.01)))@Matrix.Rotation(radians(angle),4,'X')@Matrix.Rotation(idx*.08,4,'Y')
        for obj in set(bpy.context.collection.objects)-objects_before:
            obj.data.transform(transform)


def credits():
    path=[(-1.60,.24),(1.23,.11),(2.57,1.16),(3.01,3.21),(2.33,4.94),(1.18,5.95),(-1.11,6.02),(-2.49,4.96),(-3.03,3.19),(-2.65,1.53)]
    plate=panel("Octagonal camp token",path,0,.69,"Silver",.13)
    bore(plate,box("Square punch",(0,0,2.86),(1.91,2.4,1.77),"Silver",.10))
    bore(plate,box("Lanyard slot",(0,0,5.51),(.88,2.4,.54),"Silver",.1))
    border=[(.63,-.357,5.70)]+[(path[i][0]*.89,-.357,3.09+(path[i][1]-3.09)*.9) for i in (5,4,3,2,1,0,9,8,7,6)]+[(-.64,-.357,5.72)]
    tube("Token face rim",border,.055,"Nickel")
    panel("Embossed camp crown",[(-1.10,3.76),(-1.34,4.34),(-.53,4.18),(-.05,4.76),(.47,4.16),(1.26,4.34),(1.07,3.76)],-.382,.095,"Nickel",.05)
    for strand,y in enumerate((-.43,.43)):
        dx=.30*strand
        tube("Olive token thong",[(0,0,5.42),(0,y,5.43),(.11,y,6.0),(.32,y,6.7),(.76+dx,y,7.27),(1.26+dx,y,7.51),(1.76+dx,y,7.46),(2.24+dx,y,7.03),(2.83+dx,y,6.27),(3.50+dx,y,5.43+.82*strand)],.22,"Olive",False,12)
    rod("Cord keeper",(.16,-.04,6.09),(.29,-.04,6.47),.44,"Olive",16,.05)


def trail_chalk():
    for x,color,h in ((-.97,"Chalk",7.5),(.94,"Red",7.08)):
        sides=8
        def loop(r,z,unlevel):
            return [(x+r*cos((i+.5)*2*pi/sides),r*sin((i+.5)*2*pi/sides),z+(0.20*sin(3*i+.4) if unlevel else 0)) for i in range(sides)]
        loft("Broken chalk stick",[loop(.78,.4,True),loop(.96,.83,True),loop(.99,h-.22,False),loop(.86,h,False)],color,.055)
    # A hollow kraft sleeve and an overlapping folded flap, with two tips exposed.
    octagon=[(-1.64,-1.12),(1.68,-1.12),(2.06,-.67),(2.06,.64),(1.68,1.15),(-1.68,1.15),(-2.06,.73),(-2.06,-.73)]
    loops=[[(x*s,y*s,z+.10*x) for x,y in octagon] for z,s in ((2.66,1.03),(7.66,1.03),(7.66,.94),(2.66,.94))]
    loft("Folded paper sleeve",loops,"Paper",.07,True)
    panel("Diagonal wrapper overlap",[(-1.90,7.20),(1.74,7.65),(1.87,6.39),(.34,5.51),(-1.97,5.55)],-1.16,.15,"Paper",.05)


def lamp_oil():
    profile=[(3.20,.18),(4.28,.42),(5.33,1.53),(6.13,3.35),(6.32,4.62),(5.97,6.10),(5.34,7.32),(4.13,8.40),(3.14,9.15),(2.52,10.05),(2.46,11.38),(2.62,11.72)]
    lathe("Wheel-thrown ochre jug",0,0,profile,"Clay",44,.09)
    lathe("Olive glazed belly band",0,0,[(6.09,3.28),(6.19,3.49),(6.38,4.59),(6.25,5.17),(6.10,5.73),(5.99,6.06)],"Olive",44,.065)
    lathe("Lip ferrule",0,0,[(2.52,11.36),(2.85,11.48),(2.85,12.02),(2.65,12.18)],"Brass",36,.07)
    lathe("Tapered cork",0,0,[(1.86,12.0),(1.98,12.31),(2.05,13.66),(1.87,13.88)],"Wood",20,.08)
    side=[(1.95,11.31),(3.37,11.63),(5.30,11.69),(6.41,11.35),(6.92,10.54),(7.07,9.12),(6.93,7.37),(6.42,6.17),(5.86,5.40),(5.03,6.06),(5.61,6.99),(5.95,7.94),(6.03,9.80),(5.79,10.31),(5.16,10.53),(3.20,10.41),(2.13,10.27)]
    panel("Open clay handle",side,0,1.55,"Clay",.19)
    # Curved hollow spout with a slanted pouring lip, anchored into the shoulder.
    ring_count=18
    def mouth(x,z,a,b,tilt):
        return [(x+a*cos(2*pi*i/ring_count),b*sin(2*pi*i/ring_count),z+tilt*cos(2*pi*i/ring_count)) for i in range(ring_count)]
    loops=[mouth(-1.82,10.10,1.15,1.29,-.20),mouth(-2.98,10.85,1.21,1.45,-.34),mouth(-3.92,11.58,1.15,1.43,-.37),mouth(-3.92,11.59,.82,1.03,-.33),mouth(-2.99,10.88,.86,1.04,-.28),mouth(-1.82,10.10,.80,.93,-.18)]
    loft("Flared hollow pouring spout",loops,"Clay",.07,True)


_BUILDERS = {
    "GroveWhistle": whistle, "SolarGauge": gauge, "BayFloat": bay_float, "SailTaxStamp": tax_stamp,
    "RoseGlass": rose_glass, "AcademyAstrolabe": astrolabe, "CellTag": cell_tag,
    "RitualPhaseWedge": phase_wedge, "CisternFilter": cistern_filter,
    "SarcophagusClasp": sarcophagus, "OssuaryPlaque": ossuary, "VerdictSeal": verdict_seal,
    "WinchPawl": winch_pawl, "Gold": gold_coins, "Credits": credits,
    "TrailChalk": trail_chalk, "PatrolLampOil": lamp_oil,
}


def build(item_id):
    _BUILDERS[item_id]()
