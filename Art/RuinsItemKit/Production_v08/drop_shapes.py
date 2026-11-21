"""Sculpted construct salvage. Coordinate tables use centimetres; front is -Y."""
from math import sin, cos, pi, radians
from random import Random

import bpy
import bmesh


ITEMS = {
    "M01ShoulderShard": "苔石肩甲断片", "M01StoneCore": "苔石核心",
    "M02VisorShard": "断裂盔眉", "M02SpindleCore": "幽蓝墓卫核心",
    "B01HaloShard": "背轮残段", "B01SolarCore": "日轮圣卫核心",
    "B02KnuckleShard": "重拳指节", "B02VaultCore": "典狱长核心",
    "H01PylonShard": "背拱断尖", "H01RoyalCore": "无冕之王核心",
}
PALETTE = {
    "Sandstone": ("D2B897", .84, .01), "Break": ("B89C79", .94, 0),
    "Ivory": ("E1D0BA", .69, .04), "Lichen": ("85844C", .93, 0),
    "Iron": ("697080", .59, .48), "IronEdge": ("838794", .47, .51),
    "Socket": ("424858", .74, .34), "Bronze": ("C5A070", .45, .53),
    "Crystal": ("66C4C8", .31, .09), "Vein": ("479CA2", .42, .08),
}


def material(name):
    key = "Salvage_" + name
    if key in bpy.data.materials:
        return bpy.data.materials[key]
    mat = bpy.data.materials.new(key)
    hexcode, rough, metal = PALETTE[name]
    srgb = [int(hexcode[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    rgb = tuple(((v + .055) / 1.055) ** 2.4 if v > .04045 else v / 12.92 for v in srgb)
    mat.diffuse_color = (*rgb, 1)
    mat.use_nodes = True
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    bs = nodes.get("Principled BSDF")
    bs.inputs["Base Color"].default_value = (*rgb, 1)
    bs.inputs["Roughness"].default_value = rough
    bs.inputs["Metallic"].default_value = metal
    if name not in ("Crystal", "Vein"):
        noise = nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 38 if metal else 24
        noise.inputs["Detail"].default_value = 2.3
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = .13 if metal else .23
        bump.inputs["Distance"].default_value = .0005
        links.new(noise.outputs["Fac"], bump.inputs["Height"])
        links.new(bump.outputs["Normal"], bs.inputs["Normal"])
    return mat


def mesh(name, verts, faces, mat, bevel=0):
    data = bpy.data.meshes.new(name)
    data.from_pydata([tuple(c / 100 for c in v) for v in verts], [], faces)
    data.update()
    bm = bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(data)
    bm.free()
    obj = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(obj)
    data.materials.append(material(mat))
    if bevel:
        mod = obj.modifiers.new("Worn arrises", "BEVEL")
        mod.width = bevel / 100
        mod.segments = 3
        mod.angle_limit = radians(17)
        mod.harden_normals = True
        norm = obj.modifiers.new("Broad face normals", "WEIGHTED_NORMAL")
        norm.keep_sharp = True
    return obj


def loft(name, rings, mat, bevel=0, cyclic=False):
    n, k = len(rings[0]), len(rings)
    faces = []
    for j in range(k if cyclic else k - 1):
        nxt = (j + 1) % k
        for i in range(n):
            b = (i + 1) % n
            faces.append((j*n+i,j*n+b,nxt*n+b,nxt*n+i))
    if not cyclic:
        faces.extend([tuple(reversed(range(n))),tuple(range((k-1)*n,k*n))])
    return mesh(name,[v for r in rings for v in r],faces,mat,bevel)


def prism(name, outline, front, back, mat, bevel=.10):
    return loft(name,[[(x,y,z) for x,z in outline] for y in (front, back)],mat,bevel)


def section(w,d,c=.18):
    return [(-w*(1-c),-d),(w*(1-c),-d),(w,-d*(1-c)),(w,d*(1-c)),
            (w*(1-c),d),(-w*(1-c),d),(-w,d*(1-c)),(-w,-d*(1-c))]


def stack(name, levels, mat, bevel=.11):
    return loft(name,[[(x,y,z) for x,y in section(w,d,c)] for z,w,d,c in levels],mat,bevel)


def ellipse(rx,ry,n,phase=0):
    return [(rx*cos(2*pi*i/n+phase),ry*sin(2*pi*i/n+phase)) for i in range(n)]


def gem_z(name,levels,mat="Crystal",n=8,phase=pi/8):
    return loft(name,[[(x,y,z) for x,y in ellipse(rx,ry,n,phase)] for z,rx,ry in levels],mat,.065)


def gem_front(name, x, y, z, rx, rz, depth, mat="Crystal"):
    ring=[(x+rx,y,z),(x,y,z+rz),(x-rx,y,z),(x,y,z-rz)]
    return mesh(name,ring+[(x,y-depth,z),(x,y+depth*.45,z)],
                [(i,(i+1)%4,4) for i in range(4)]+[(i,5,(i+1)%4) for i in range(4)],mat,.075)


def cut(obj,cutter):
    mod=obj.modifiers.new("Machined aperture","BOOLEAN")
    mod.operation="DIFFERENCE"
    mod.object=cutter
    bpy.context.view_layer.objects.active=obj
    bpy.ops.object.modifier_move_to_index(modifier=mod.name,index=0)
    bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.data.objects.remove(cutter,do_unlink=True)


def badge(name,x,y,z,rx,rz):
    prism(name+" recessed setting",[(x+rx,z),(x,z+rz),(x-rx,z),(x,z-rz)],y-.15,y+1.2,"Sandstone",.18)
    gem_front(name+" mineral",x,y-.22,z,rx*.76,rz*.76,rx*.32)


def moss(name,point,rx,ry,surface,seed):
    rng=Random(seed)
    n=24
    shift=rng.random()*pi
    contour=[1+.12*sin(3*2*pi*i/n+shift)+.14*sin(5*2*pi*i/n)+rng.uniform(-.07,.07) for i in range(n)]
    rings=[]
    for scale,h in ((.85,-.18),(1,.02),(.86,.29),(.46,.47),(.07,.54)):
        ring=[]
        for i in range(n):
            a=2*pi*i/n
            x=point[0]+rx*scale*cos(a)*contour[i]
            y=point[1]+ry*scale*sin(a)*contour[i]
            ring.append((x,y,surface(x,y)+h))
        rings.append(ring)
    return loft(name,rings,"Lichen",.04)


def curved_lichen(name, surface, center, radii, seed):
    """Sample the attached patch in the shell's coordinates, including its underside."""
    rng = Random(seed)
    phase = rng.uniform(-1,1)
    n = 34
    outline = []
    for i in range(n):
        t = 2*pi*i/n
        wave = 1+.19*sin(3*t+phase)+.14*sin(5*t-.4)+.065*cos(7*t+phase)
        outline.append((radii[0]*(cos(t)+.16*sin(2*t))*wave, radii[1]*sin(t)*wave))
    rings = []
    for size, lift in ((.90,-.13),(1,.04),(.94,.22),(.70,.34),(.38,.42),(.07,.40)):
        rings.append([surface(center[0]+du*size,center[1]+dv*size,lift)
                      for du,dv in outline])
    return loft(name,rings,"Lichen",.035)


def shoulder():
    # Axial form of a hollow cap. A diagonal fracture removes the front-left
    # corner; the rolled front-right lip is an intact part of the shoulder.
    def surface(deg,v,lift=0):
        a=radians(deg)
        fracture=max(0,min(1,(deg-82)/77))
        recess=fracture**1.34*(3.5+.54*sin(a*17)+.39*cos(a*27))
        near=-6.35+recess
        far=6.20+.27*cos(a*2)
        crown=max(0,sin(pi*v))**.88
        xx=(8.36+1.46*crown+lift)*cos(a)
        yy=near+(far-near)*v+.24*sin(a*2.4)+lift*.20*(2*v-1)
        zz=1.92+(7.02+2.86*crown+lift)*sin(a)+.56*cos(a*1.6)
        return xx,yy,zz
    count=40
    sections=[0,.05,.13,.27,.46,.66,.82,.94,1]
    angles=[-9+194*i/count for i in range(count+1)]
    nx=len(angles)
    nv=len(sections)
    points=[]
    for inner in (False,True):
        for v in sections:
            for a in angles:
                wall=2.12+.53*max(0,min(1,(a-82)/72))
                points.append(surface(a,v,-wall if inner else 0))
    faces=[]
    for k in (0,1):
        shift=k*nx*nv
        for j in range(nv-1):
            for i in range(nx-1):
                p=shift+j*nx+i
                faces.append((p,p+1,p+nx+1,p+nx))
    # Triangulate only the exposed broken face. Each triangle is deliberately
    # local in angle and depth so the interior cannot acquire giant cap spikes.
    broken_faces=[]
    cap_segments_front={}
    cap_segments_back={}
    for j,v in ((0,0),(nv-1,1)):
        rings=[[j*nx+i for i in range(nx)]]
        for depth in (.32,.68):
            idx=[]
            for i,a in enumerate(angles):
                wall=2.12+.53*max(0,min(1,(a-82)/72))
                x,y,z=surface(a,v,-wall*depth)
                chip=max(0,min(1,(a-75)/50)) if j==0 else .35
                rough=(sin(i*1.45+depth*7)+.53*sin(i*2.79-depth*8))
                idx.append(len(points))
                points.append((x+.14*chip*rough,y+.49*chip*rough,z+.11*chip*cos(i)))
            rings.append(idx)
        rings.append([(nv+j)*nx+i for i in range(nx)])
        for row in range(3):
            for i,a in enumerate(angles[:-1]):
                a0,a1=rings[row][i:i+2]
                b0,b1=rings[row+1][i:i+2]
                if (j==0 and a>78) or (j==nv-1 and a>154):
                    broken_faces.extend((len(faces),len(faces)+1))
                    faces.extend([(a0,b0,b1),(a0,b1,a1)])
                else:
                    faces.append((a0,b0,b1,a1))
        # Connect intermediate end points to the shared angles at the feet.
        for i in (0,count):
            cap=[r[i] for r in rings]
            if j==0:
                cap_segments_front[i]=cap
            else:
                cap_segments_back[i]=cap
    for i in (0,count):
        side=[]
        for j in range(nv):
            if j==0:
                side.append(cap_segments_front[i])
            elif j==nv-1:
                side.append(cap_segments_back[i])
            else:
                wall=2.12+.53*max(0,min(1,(angles[i]-82)/72))
                ids=[j*nx+i]
                for depth in (.32,.68):
                    ids.append(len(points))
                    points.append(surface(angles[i],sections[j],-wall*depth))
                ids.append((nv+j)*nx+i)
                side.append(ids)
        for r in range(nv-1):
            for k in range(3):
                faces.append((side[r][k],side[r][k+1],side[r+1][k+1],side[r+1][k]))
    shell=mesh("Fractured cast shoulder with concave underside",points,faces,"Sandstone",.08)
    shell.data.materials.append(material("Break"))
    for i in broken_faces:
        shell.data.polygons[i].material_index=1

    # An integral relief around the curved outer shoulder surface. Both rolled
    # borders taper into the fractured face rather than drifting above it.
    for label,anchor,start,end in (("Raised front arris",.17,-7,176),("Trailing cast rim",.91,-6,178)):
        rings=[]
        for i in range(40):
            t=i/39
            a=start+(end-start)*t
            taper=min(1,.12+t*11,.12+(1-t)*11)
            v=anchor+.065*cos(radians(a)*2.25)
            rings.append([surface(a,v+dv*taper,l*taper) for dv,l in
                          ((-.039,-.08),(-.033,.11),(-.014,.23),(.021,.21),(.040,.015),(.037,-.11))])
        loft(label,rings,"Sandstone",.055)
    curved_lichen("Joined olive moss colony",surface,(115,.24),(26,.135),34)
    curved_lichen("Back shoulder lichen",surface,(61,.71),(13,.108),86)
    curved_lichen("Edge lichen remnant",surface,(98,.84),(6,.055),17)


def stone_core():
    n=13
    rng=Random(95)
    scale=[rng.uniform(.89,1.10) for _ in range(n)]
    offsets=[rng.uniform(-.30,.30)+1.08*sin(2*pi*i/n+.60)+.32*cos(4*pi*i/n)
             for i in range(n)]
    levels=[(-6.3,1.4),(-5.05,3.9),(-2.6,5.7),(-.84,6.3),(1.05,6.1),(3.55,5.6),(5.55,3.9),(6.45,1.9)]
    rings=[]
    for j,(z,r) in enumerate(levels):
        ring=[]
        for i in range(n):
            a=2*pi*i/n
            rshift=.20*sin(a*3+j)*r/6
            ring.append(((r+rshift)*scale[i]*cos(a)+.14*z,(r+rshift)*scale[i]*sin(a)*.85,
                         z+(offsets[i] if 1<=j<=6 else .15*offsets[i])))
        rings.append(ring)
    loft("Stone lower shell",rings[:4],"Sandstone",.18)
    loft("Exposed equatorial mineral",[[(x*.971,y*.971,z) for x,y,z in r] for r in rings[3:5]],"Vein",.10)
    loft("Stone upper shell",rings[4:],"Sandstone",.18)
    badge("Chest nodule",0,-5.23,-.10,2.7,2.8)
    def lobe_surface(deg,height,lift):
        # Barycentric-like interpolation across the same two ring spacings used
        # for the faceted rock, keeping the lichen attached on sloping surfaces.
        index=deg/360*n
        low=int(index//1)
        f=index-low
        side=int(height//1)
        h=height-side
        xyz=[]
        for c in range(3):
            lower=rings[side][low%n][c]*(1-f)+rings[side][(low+1)%n][c]*f
            upper=rings[side+1][low%n][c]*(1-f)+rings[side+1][(low+1)%n][c]*f
            xyz.append(lower*(1-h)+upper*h)
        a=radians(deg)
        return (xyz[0]+lift*.65*cos(a),xyz[1]+lift*.65*sin(a),xyz[2]+lift*.76)
    curved_lichen("Lichen on fractured upper shell",lobe_surface,(-30,5.70),(24,.47),14)
    curved_lichen("Basal lichen scale",lobe_surface,(-56,1.85),(15,.26),22)


def visor():
    # Extruded armour band curves around the face in plan.
    xs=[-7.4,-6.35,-4.6,-2.3,0,2.1,3.7,4.7,5.8,7.1]
    top=[2.45,2.72,3.05,3.4,3.8,4.3,4.4,4.8,4.85,4.2]
    lower=[-4.1,-4.6,-4.2,-3.85,-3.5,-2.9,-1.3,-1.6,-.1,.5]
    def face(x):
        return .058*x*x-3.0
    def strip(name,zlo,zhi,offset,thick,mat):
        rings=[]
        for i,x in enumerate(xs):
            y=face(x)+offset
            rings.append([(x,y,zlo[i]),(x,y,zhi[i]),(x,y+thick,zhi[i]),(x,y+thick,zlo[i])])
        loft(name,rings,mat,.13)
    slit_bottom=[1.0+.11*x for x in xs]
    strip("Lower broken visor wall",lower,slit_bottom,.31,1.19,"Iron")
    strip("Recessed turquoise visor lens",slit_bottom,[v+1.04 for v in slit_bottom],.50,.73,"Vein")
    strip("Projecting brow rim",[v+.87 for v in slit_bottom],top,-.20,1.60,"IronEdge")
    crest=[(-6.76,2.71),(-5.7,4.7),(-3.55,6.4),(-1,7.48),(1.7,7.9),(3.3,7.6),(4.7,6.25),(6.14,4.60)]
    rings=[]
    for x,z in crest:
        base=2.08+.10*(x+6.76)
        y=face(x)
        rings.append([(x,y+.15,base),(x,y+.23,base+.35*(z-base)),
                      (x,y+.92,z),(x,y+1.42,z+.07),(x,y+2.38,base+.47*(z-base)),(x,y+2.57,base)])
    loft("Swept helmet ridge",rings,"Iron",.17)
    # A surviving fastening tab rises out of the brow rim at its broken end.
    tab=[(3.95,3.15),(4.22,5.57),(4.58,6.09),(5.18,6.02),(5.45,4.26),(5.33,3.34)]
    loft("Raised brow fastening lug",
         [[(x,face(x)+dy,z) for x,z in tab] for dy in (-.35,.95)],"IronEdge",.14)


def spindle_core():
    gem_z("Visible longitudinal crystal",[(1.8,1,.85),(4,2.15,1.95),(11.7,2,1.65),(13.5,.27,.24)])
    outline=[(1.0,2.2),(2.15,4.5),(3,8.55),(2.75,10.9),(1.35,13.6),(2.2,14.55),
             (3.6,13.05),(4.95,10.55),(5.0,8.55),(3.15,4.1),(2.3,2.0)]
    for side in (-1,1):
        p=[(side*x,z) for x,z in outline]
        rings=[[(x*s,y,z) for x,z in p] for y,s in ((-2.42,.92),(-1.72,1.06),(1.25,1.0),(2.2,.85))]
        loft("Angular enclosing cheek",rings,"Iron",.14)
        trim=[(side*x,z) for x,z in [(1.0,2.2),(2.15,4.5),(3,8.55),(2.75,10.9),(1.35,13.6),
                                      (1.68,13.92),(3.16,11.1),(3.47,8.52),(2.61,4.45),(1.47,1.98)]]
        prism("Gold seam on cheek",trim,-2.49,-2.14,"Bronze",.075)
    stack("Bottom stem",[(0,1.64,1.48,.33),(.55,1.85,1.6,.33),(2.22,1.85,1.6,.33)],"Socket")
    stack("Lower bezel",[(1.75,1.93,1.83,.4),(2.05,2.4,2.09,.4),(2.75,2.28,2.19,.4)],"Bronze")
    gem_z("Armoured top boss",[(13.38,1.65,1.8),(13.82,3.08,2.48),(14.67,3.15,2.55),(15.68,2.05,1.75),(16.03,.65,.54)],"Iron",10)
    gem_z("Top gasket",[(13.5,2.55,2.18),(13.85,3.03,2.48)],"Bronze",10)
    prism("Rear spine",[(-1,2.4),(-1.7,9),(-1.2,13.72),(1.2,13.72),(1.7,9),(1,2.4)],1.61,2.3,"Socket")


def halo_shard():
    def band(name,low,high,depth,mat):
        rings=[]
        for i in range(25):
            a=radians(-44+88*i/24)
            ring=[]
            for j,(r,y) in enumerate([(low,-depth*.84),(low+.45,-depth),(high-.35,-depth),
                                      (high,-depth+.36),(high,depth-.43),(high-.38,depth),
                                      (low+.3,depth),(low,depth*.84)]):
                delta=(.85*sin(1.84*j+i*.45)+.24*cos(i+j)) if i in (0,24) else 0
                r+=.09*sin(i*.68+j*.2)
                t=a+radians(delta*2.5)
                ring.append((r*sin(t),y,r*cos(t)-11.5))
            rings.append(ring)
        loft(name,rings,mat,.16)
    band("Shattered inner voussoir",15.5,19.45,2.82,"IronEdge")
    band("Outer halo stone",19.2,21.15,2.95,"Ivory")
    prism("Bronze ray saddle",[(-2.4,5.0),(2.4,5.0),(2.7,9.3),(2.35,10.18),(-2.35,10.18),(-2.7,9.3)],-3.5,3.5,"Bronze",.26)
    prism("Single surviving sunray",[(-2.13,9.87),(2.22,9.87),(1.82,15.35),(-1.73,15.62)],-2.56,2.5,"Ivory",.27)


def rotor(name,levels,mat,n=40,bevel=.12):
    return loft(name,[[(rx*cos(2*pi*i/n),y,rz*sin(2*pi*i/n)) for i in range(n)] for y,rx,rz in levels],mat,bevel)


def solar_core():
    rotor("Rear axle",[(-.3,4.9,4.9),(4.3,4.55,4.55),(5.6,3.85,3.85),(8.25,3.95,3.95),
                       (8.65,3.63,3.63)],"Sandstone",20)
    rotor("Rear axle collar",[(6.65,4.05,4.05),(7.15,4.66,4.66),(8.0,4.66,4.66),(8.25,4.13,4.13)],"Bronze",24)
    rotor("Thick wheel body",[(-4.1,9.65,9.65),(-3.38,10.8,10.8),(1.42,10.8,10.8),(2.38,10.15,10.15),
                              (3.72,7.48,7.48)],"Ivory")
    rotor("Old gold concentric retainer",[(-4.82,7.24,7.24),(-4.65,8.85,8.85),(-3.97,9.12,9.12)],"Bronze")
    rotor("Stone front seat",[(-6,5.85,5.85),(-5.4,6.78,6.78),(-4.4,7.25,7.25)],"Sandstone",24)
    for i in range(6):
        a=2*pi*i/6
        def turn(r,w):
            return (r*sin(a)+w*cos(a),r*cos(a)-w*sin(a))
        outline=[turn(r,w) for r,w in [(6.65,-.9),(9.45,-1.54),(10.95,-1.13),(10.95,1.13),(9.45,1.54),(6.65,.9)]]
        prism("Bronze radial locking shoe",outline,-5.40,-3.57,"Bronze",.20)
        prism("Back radial rib",[turn(r,w) for r,w in [(4.35,-.72),(8.99,-1.13),(9.43,.93),(4.35,.72)]],2.42,3.67,"Sandstone",.14)
    gem_front("Crown of solar mineral",0,-5.95,0,4.66,5.15,1.62)


def knuckle():
    profile=[(-6.8,.90),(-5.84,.15),(5.18,.1),(6.20,1.06),(6.35,5.91),(5.88,7.10),
             (3.55,7.45),(2.0,6.34),(-4.4,5.72),(-6.64,4.32),(-6.74,1.80)]
    # The sagittal profile is extruded along X, exposing the transverse joint on both sides.
    slices=[]
    for x,chip in [(-3.78,.65),(-3.43,.23),(-2.76,.03),(-2.41,.37),(-2.04,.66),
                   (-1.83,.10),(-.85,.01),(-.34,.31),(.06,.05),(1.47,0),(2.53,.20),(3.78,.43)]:
        ring=[]
        for i,(y,z) in enumerate(profile):
            displacement={0:(1.35,.65),1:(.41,.36),9:(.035,-.05),10:(.62,.25)}
            uy,uz=displacement.get(i,(0,0))
            ring.append((x,y+chip*uy,z+chip*uz))
        slices.append(ring)
    obj=loft("Battered phalanx knuckle",slices,"Iron",.26)
    n=28
    def bearing(name,levels,mat):
        return loft(name,[[(x,3.13+r*cos(2*pi*i/n),3.35+r*sin(2*pi*i/n)) for i in range(n)] for x,r in levels],mat,.1)
    bore=bearing("Transverse machining tool",[(-6.2,1.76),(6.2,1.76)],"Socket")
    cut(obj,bore)
    for sign in (-1,1):
        ring=loft("Visible axle bearing",[
            [(sign*x,3.13+r*cos(2*pi*i/n),3.35+r*sin(2*pi*i/n)) for i in range(n)]
            for x,r in [(3.65,2.74),(4.16,2.94),(4.48,2.66),(4.48,1.85),(4.18,1.72),(3.65,1.72)]],
            "IronEdge",.09,cyclic=True)
    loft("Forged knuckle crown",[[(x,y,z) for y,z in [(.06,6.1),(1.2,8.0),(2.1,8.63),(5.38,8.5),
                                                       (6.02,7.0),(5.55,6.0)]] for x in (-3.17,3.17)],"Iron",.33)


def key_profile():
    return [(3.4*cos(radians(-52+284*i/30)),13.8+3.4*sin(radians(-52+284*i/30)))
            for i in range(31)]+[(-2.82,4.65),(2.82,4.65)]


def vault_core():
    shell=stack("Chest lock housing",[(.2,7.9,5.1,.18),(1,8.55,5.9,.17),(3.3,8.5,5.85,.19),
                                      (15.9,6.45,5.17,.23),(18.9,5.63,4.72,.24),(20.25,4.61,4.05,.25)],"Iron",.24)
    key=key_profile()
    cut(shell,prism("Front socket bore",key,-8,-.8,"Socket",0))
    # Side inspection window has its own aperture and shares one interior crystal.
    yz=[(-2.25,5.22),(2.53,5.22),(2.38,15.13),(1.6,15.72),(-1.73,15.48)]
    cut(shell,loft("Inspection bore",[[(x,y,z) for y,z in yz] for x in (-10,10)],"Socket"))
    outer=[(x*1.53,10.87+(z-10.87)*1.30) for x,z in key]
    loft("Cast keyhole surround",[
        [(x,-6.46,z) for x,z in outer],[(x,-6.59,z) for x,z in key],
        [(x,-4.15,z) for x,z in key],[(x,-4.2,z) for x,z in outer]],"Bronze",.16,cyclic=True)
    gem_z("Captive faceted heart",[(3.38,2.65,2.95),(5.02,4.98,4.48),(13.89,5.23,4.65),
                                   (16.24,4.04,4.02),(17.95,1.05,.93)],"Crystal",10)
    # A bronze wrap of limited height survives along the keyed block.
    stack("Base binding",[(.32,8.05,5.30,.26),(1.11,8.60,5.99,.24),(2.78,8.60,5.99,.24),
                          (3.02,8.35,5.78,.25)],"Bronze",.15)
    prism("Crown clamp",[(-2.72,18.08),(2.72,18.08),(2.68,20.25),(1.88,20.91),(-1.88,20.91),(-2.72,20.25)],-4.39,4.35,"Bronze",.17)
    for side in (-1,1):
        for z,w in [(4.22,8.04),(15.50,6.51)]:
            outline=[(side*(w-.52),z),(side*(w+.40),z+.27),(side*(w+.37),z+1.61),(side*(w-.84),z+1.84)]
            prism("Side window bolster",outline,-3.88,3.85,"Bronze",.17)


def pylon():
    base=[(-4.7,.2),(-.84,.51),(.03,1.22),(2.30,1.58),(4.46,3.05),(4.55,6.12),(-4.74,6.12)]
    rings=[[(x*.96+shift,y,z+dz) for x,z in base] for y,shift,dz in [(-3.6,-.22,0),(-.18,0,.43),(3.55,.06,1.50)]]
    loft("Fractured lowest course",rings,"Ivory",.17)
    stack("Lower projecting cornice",[(5.59,4.91,3.65,.14),(5.89,5.35,4.10,.15),
                                     (6.94,5.39,4.14,.16),(7.31,4.94,3.76,.14)],"Bronze",.13)
    body=stack("White pylon masonry",[(6.80,4.55,3.57,.13),(9.78,4.42,3.53,.13),
                                      (15.68,4.19,3.44,.13),(16.38,4.14,3.42,.14)],"Ivory",.12)
    inner=[(-.91,7.40),(.91,7.40),(.88,12.07),(0,13.44),(-.88,12.07)]
    cut(body,prism("Lancet recess",inner,-5,-2.35,"Socket",0))
    # Three fine, uneven mason's bedding joints. Restrict cuts to the outer
    # surface so the core of the pier remains continuous and the sill is intact.
    for seam in [[(-4.7,10.36),(-3.53,10.37),(-2.68,10.86),(-1.40,10.80)],
                 [(1.48,14.93),(2.54,14.87),(3.20,15.22),(4.66,15.16)],
                 [(2.42,7.11),(2.57,8.31),(3.31,9.10),(3.85,9.13),(4.66,9.19)]]:
        pts=[(x,z+.075) for x,z in seam]+[(x,z-.06) for x,z in reversed(seam)]
        cut(body,prism("Pylon masonry seam cut",pts,-4,-3.22,"Break",0))
    prism("Recessed cyan lancet",inner,-3.10,-2.56,"Crystal",.075)
    outline=[(-1.61,7.06),(-.96,7.06),(-.87,12.0),(0,13.27),(.87,12.0),(.96,7.06),
             (1.61,7.06),(1.56,12.27),(0,14.49),(-1.56,12.27)]
    prism("Lancet stone edging",outline,-4.01,-3.13,"Bronze",.12)
    stack("Upper capital",[(15.99,4.23,3.48,.17),(16.48,5.11,4.10,.16),
                            (17.70,5.09,4.09,.16),(18.26,4.59,3.68,.16),(18.71,4.03,3.29,.15)],"Bronze",.14)
    rings=[]
    for y,offset in [(-3.10,0),(-.70,.65),(2.48,-.05),(3.05,-.63)]:
        outline=[(-3.91,18.44),(3.75,18.44),(3.10,20.11),(2.80,23.59),(.82,22.53),
                 (-.32,21.88),(-1.66,21.61),(-3.09,20.09)]
        rings.append([(x,y,z+offset*(z-18.44)/5.15) for x,z in outline])
    peak=loft("Sheared pinnacle",rings,"Ivory",.17)
    seam=[(-2.78,20.7),(-1.95,20.93),(-.44,20.97),(.22,21.32),(.85,22.75)]
    pts=[(x-.085,z+.06) for x,z in seam]+[(x+.05,z-.08) for x,z in reversed(seam)]
    cut(peak,prism("Pinnacle split",pts,-3.70,-2.52,"Break",0))


def royal_core():
    gem_z("Faceted sovereign heart",[(1.98,1.51,1.51),(9.89,7.10,7.10),(12.82,7.74,7.74),
                                     (19.67,3.18,3.18),(21.24,.77,.77)],"Crystal",8,pi/8)
    levels=[(2.0,2.75,1.05),(4.7,4.64,1.18),(8.55,6.92,1.52),(12.12,8.37,1.75),
            (15.48,7.67,1.70),(18.71,6.08,1.41),(20.88,3.68,1.17),(22.47,1.47,.93)]
    for k in range(4):
        a=-pi/2+2*pi*k/4
        rings=[]
        for z,r,w in levels:
            ring=[]
            for side,offset in [(-.78,0),(-1,-.45),(-.73,-1.22),(.73,-1.22),(1,-.45),(.78,0),(0,.24)]:
                ring.append(((r+offset)*cos(a)-side*w*sin(a),(r+offset)*sin(a)+side*w*cos(a),z))
            rings.append(ring)
        loft("Ivory pointed vault rib",rings,"Ivory",.16)
    gem_z("Lower bronze mounting cup",[(0,2.92,2.92),(.49,3.36,3.36),(2.04,3.87,3.87),
                                       (2.62,3.66,3.66)],"Bronze",10)
    gem_z("Capstone mortise",[(21.18,1.75,1.75),(22.43,2.11,2.11),(23.66,1.79,1.79),
                              (25.61,.16,.16)],"Bronze",5,pi/10)


MODELS = dict(zip(ITEMS, (shoulder, stone_core, visor, spindle_core, halo_shard,
                         solar_core, knuckle, vault_core, pylon, royal_core)))


def build(item_id):
    MODELS[item_id]()

