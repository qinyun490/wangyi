"""Camp medical supplies, stone vest and seven area keys. Dimensions in cm."""
from math import pi, sin, cos
import kit_geom as g


def ribbon(name, path_yz, middle, width, thickness, mat):
    loops=[]
    for i,(y,z) in enumerate(path_yz):
        y1,z1=path_yz[max(0,i-1)]
        y2,z2=path_yz[min(len(path_yz)-1,i+1)]
        length=max(.0001,((y2-y1)**2+(z2-z1)**2)**.5)
        dy,dz=-(z2-z1)/length*thickness/2,(y2-y1)/length*thickness/2
        loops.append([(middle-width/2,y+dy,z+dz),(middle+width/2,y+dy,z+dz),
                      (middle+width/2,y-dy,z-dz),(middle-width/2,y-dy,z-dz)])
    return g.rings(name,loops,mat,.075)


def wrap():
    path=[]
    for i in range(200):
        a=2*pi*3.75*i/199
        r=.52+(3.90-.52)*i/199
        path.append((r*cos(a),4.02+r*sin(a)))
    # Coil ends tangent to the ground and continues as one unrolled cloth.
    path.extend([(1.2,.13),(2.1,.16),(3.25,.12),(5.10,.32),(6.15,.22)])
    ribbon("Uninterrupted spiral of linen",path,0,9.65,.78,"linen")
    binder=[(4.35*cos(2*pi*i/81),4.08+4.18*sin(2*pi*i/81)) for i in range(82)]
    ribbon("Folded binding tape",binder,-2.31,1.75,.22,"parchment")
    g.turn("Boxwood button",(-2.31,-4.17,4.25),[(-.41,.85),(-.23,1.01),(.06,.97)],"wood",20,'Y')
    g.line("Securing button thread",[(-2.73,-4.58,4.24),(-2.31,-4.70,4.30),(-1.91,-4.58,4.23)],.11,"cord")
    for a in (0,pi/2):
        g.line("Olive stitch",[(1.73+cos(a)*t,-3.92,4.40+sin(a)*t) for t in (-.77,0,.77)],.115,"olive")


def fieldkit():
    def rim(z,w,d,c):
        return [(w*x,d*y,z) for x,y in [(-1+c,-1),(1-c,-1),(1,-1+c),(1,1-c),(1-c,1),
                                          (-1+c,1),(-1,1-c),(-1,-1+c)]]
    g.rings("Folded canvas satchel",[rim(z,w,d,c) for z,w,d,c in [
        (.4,10.6,4.05,.22),(1.24,12,4.61,.20),(3.49,12.80,4.8,.23),
        (9.52,11.61,4.14,.25),(14.91,10.76,3.38,.27),(15.23,10.20,3.19,.26)]],"parchment",.40)
    yz=[(3.90,6.61),(4.13,12.5),(3.85,15.92),(2.23,17.01),(0,17.32),
        (-2.36,16.91),(-3.64,15.84),(-4.77,12.3),(-4.76,10.21),(-4.39,9.62)]
    ribbon("Olive canvas weather flap",yz,0,22.18,.62,"olive")
    ribbon("Leather tongue and body strap",[(4.29,2.7),(4.39,13.4),(3.68,16.7),(1.83,17.63),
            (-1.63,17.53),(-3.62,16.74),(-4.86,13.35),(-5.16,10.20),(-5.14,3.43)],0,3.94,.37,"leather")
    g.turn("Wood toggle",(0,-5.32,7.50),[(-3.62,.61),(-3.31,.87),(3.31,.87),(3.62,.61)],"wood",18,'X')
    g.line("Toggle keeper",[(-1.44,-4.73,8.4),(-1.28,-6.14,7.77),(1.28,-6.14,7.77),(1.44,-4.73,8.4)],.11,"cord")
    for x in (-9.88,9.88):
        g.line("Canvas piped side seam",[(x*.91,-3.3,14.0),(x,-4.34,9.2),(x*1.05,-4.65,3.17),
                                        (x*.96,-4.41,1.34)],.21,"cord")
    g.turn("Spare bandage roll",(0,1,13.57),[(-10.33,2.0),(-10,2.72),(11.93,2.72),(12.23,2.45)],"linen",32,'X')
    for end in (-10.35,12.26):
        spiral=[]
        for i in range(62):
            a=2*pi*2.80*i/61
            r=.26+2.05*i/61
            spiral.append((end,1+r*cos(a),13.57+r*sin(a)))
        g.line("Bandage rolled selvage",spiral,.11,"parchment")


def tonic():
    # One solid liquid volume is surrounded by a closed hollow tinted glass flask.
    profile=[(0,2.52),(.32,2.84),(.90,3.04),(7.35,3.04),(7.95,2.78),(8.81,1.73),
             (9.12,1.63),(10.48,1.63),(10.48,1.37),(9.13,1.37),(8.79,1.44),
             (7.69,2.52),(7.21,2.74),(1.03,2.74),(.49,2.35)]
    flask=g.turn("Olive glass and bottle shoulder",(0,0,0),profile,"glass",16,edge=.055)
    glass=g.material('glass').copy()
    glass.name="Field tonic · tinted glass"
    shader=glass.node_tree.nodes.get('Principled BSDF')
    shader.inputs["Transmission Weight"].default_value=.71
    shader.inputs["Roughness"].default_value=.23
    shader.inputs["IOR"].default_value=1.44
    flask.data.materials[0]=glass
    g.turn("Tonic contents with meniscus",(0,0,0),[(.52,2.29),(.98,2.68),(5.61,2.68),(5.67,2.65),
            (5.59,2.45)],"olive",20)
    g.turn("Stone neck bead",(0,0,0),[(9.54,1.72),(9.76,1.95),(10.48,1.95),(10.65,1.74)],"limestone",16)
    g.turn("Cork stopper",(0,0,0),[(10.46,1.36),(10.77,1.58),(12.19,1.74),(12.39,1.52)],"wood",14)
    ribbon("Leather stopper tether",[(1.54,10.1),(1.49,11.84),(.77,12.49),(-.81,12.49),
                                   (-1.73,12.20),(-2.02,10.59),(-1.86,8.90)],.41,.91,.17,"leather")
    g.badge("Tether pin",.41,-1.97,9.31,.34,"brass",14)
    g.line("Dosage tick",[(-.98,-2.85,4.39),(-.40,-2.96,4.39),(.42,-2.96,4.39)],.12,"linen")


def vest():
    def panel(name, width, side, levels, mat):
        loops=[]
        for z,fac,d in levels:
            ring=[]
            for skin in (0,1):
                order=range(15) if skin==0 else reversed(range(15))
                for k in order:
                    x=width*(k/7-1)*fac
                    u=min(abs(x)/(width*fac),1)
                    ring.append((x,side*(d*(1-.28*u*u)-skin*1.05),z+1.52*u*u))
            loops.append(ring)
        g.rings(name,loops,mat,.36)
    panel("Three-quarter breastplate",20.4,-1,[(18,.85,11.0),(26,.99,13.15),(35,1,12.7),
          (41,.73,10.60),(43,.46,9.16)],"limestone")
    panel("Curved rear stone plate",19.65,1,[(9,.82,9.32),(21,.97,10.57),
          (33,1,9.50),(40,.61,8.15)],"slate")
    for z,w,h in [(6,16.4,8.0),(12.9,17.5,7.0),(18.9,18.4,4.0)]:
        panel("Lapped sandstone belly band",w,-1,[(z,.89,9.25),(z+2,1,10.75),(z+h,.98,10.58)],"limestone")
    for side in (-1,1):
        ribbon("Shoulder leather bridge",[(-9.60,37.22),(-8.60,42.13),(-5.2,46.29),(0,47.20),
               (4.13,45.94),(7.69,42.72),(8.45,36.14)],side*10.32,5.05,.83,"leather")
        for h in (13.1,20.86):
            points=[(side*15.4,-7.8,h),(side*18.0,-4.7,h+.3),(side*18.9,.12,h+.68),
                    (side*17.81,5.01,h+.5),(side*15.26,7.92,h)]
            edge=[(x,y,z+1.43) for x,y,z in points]
            g.rings("Adjustable side closure",[[(x-.38,y,z-1.43),(x+.38,y,z-1.43),
                    (x+.38,y,z+1.43),(x-.38,y,z+1.43)] for x,y,z in points],"leather",.13)
            g.line("Strap topstitch",edge,.10,"cord")
    g.outline("Breaststone escutcheon",[(-3.21,31.8),(0,34.95),(3.21,31.8),(0,27.33)],-13.14,.89,"brass",.18)


def aperture(name,poly,x,z,w,y,mat):
    pts=[(x+u,y,z+v) for u,v in poly]
    return g.line(name,pts,w,mat,True)


def key_stem(length, shaft, cuts, mat, turn=1):
    g.turn("Forged key shank",(0,0,0),[(0,shaft*.71),(.34,shaft),(length,shaft),(length+.25,shaft*.7)],mat,12)
    for z in (length-1.0,length-.43):
        g.turn("Bow ferrule",(0,0,z),[(0,shaft),(.09,shaft*1.32),(.29,shaft*1.32),(.38,shaft)],"brass",16)
    for z,h,reach in cuts:
        outline=[(turn*.28,z),(turn*(reach-.19),z),(turn*reach,z+.20),(turn*reach,z+h-.21),
                 (turn*(reach-.21),z+h),(turn*.28,z+h)]
        g.outline("Warded bit",outline,0,.87,mat,.095)


def guard_key():
    key_stem(8.45,.60,[(.66,1.21,2.64),(2.42,.70,2.12)],"iron")
    poly=[(-2.55,2.04),(-1.60,2.35),(0,1.98),(1.60,2.35),(2.55,2.04),(2.16,-.65),
          (1.28,-1.66),(0,-2.52),(-1.28,-1.66),(-2.16,-.65)]
    aperture("Shield-shaped bow",poly,0,10.42,.43,0,"iron")
    g.line("Guard shield brace",[(-1.98,0,10.42),(0,-.16,9.58),(1.98,0,10.42)],.29,"brass")


def solar_seal():
    g.turn("Solar seal die",(0,0,4.12),[(-1.13,3.0),(-.85,3.75),(.64,3.75),(1.12,3.06)],"brass",32,'Y')
    g.badge("Sandstone seal face",0,-1.14,4.12,2.85,"ivory",24)
    g.badge("Amber sun",0,-1.43,4.12,1.22,"gold",16)
    for i in range(8):
        a=2*pi*i/8
        g.line("Solar ray",[(r*cos(a),-1.40,4.12+r*sin(a)) for r in (1.61,2.39)],.14,"brass")
    g.ellipse("Seal thong ring",(0,0,8.10),1.03,.72,.23,"brass")
    g.turn("Seal rear boss",(0,0,4.12),[(.79,1.62),(1.44,1.39),(2.35,.83)],"wood",16,'Y')


def pump_valve():
    g.ellipse("Cast valve handwheel",(0,0,7.2),6.4,6.4,.71,"iron",64)
    for i in range(5):
        a=2*pi*i/5+pi/2
        g.line("Cranked valve spoke",[(1.0*cos(a),-.88,7.2+1.0*sin(a)),
               (3.1*cos(a+.13),-.48,7.2+3.1*sin(a+.13)),(6.30*cos(a+.20),0,7.2+6.30*sin(a+.20))],.45,"brass")
    g.turn("Square drive shank",(0,0,7.2),[(-1.51,1.29),(-.91,1.75),(.52,1.52),(1.13,1.05),
           (3.8,1.05),(4.05,.94)],"iron",4,'Y')
    g.badge("Oxidized centre cap",0,-1.65,7.2,.91,"teal",8)


def market_key():
    key_stem(7.7,.45,[(.46,.88,1.85),(1.71,.95,2.55),(3.03,.64,1.65)],"brass",-1)
    g.outline("Sail key handle",[(-2.94,8.18),(2.66,8.18),(2.23,8.80),(-2.76,8.95)],0,.99,"brass",.11)
    g.line("Mast and clew",[(.32,0,8.42),(.32,0,13.16)],.29,"brass")
    g.outline("Red sail inlay",[(-2.61,9.18),(-.65,12.1),(.19,13.02),(-.01,9.32)],0,.66,"red",.15)
    g.line("Starboard stay",[(.38,0,12.51),(2.26,0,9.34),(.37,0,9.20)],.21,"brass")


def chapel_seal():
    poly=[(-2.51,0),(2.51,0),(2.51,3.68),(1.91,4.88),(0,6.67),(-1.91,4.88),(-2.51,3.68)]
    g.outline("Lancet seal backing",poly,0,1.32,"ivory",.21)
    aperture("Leaded lancet border",poly,0,0,.23,-.71,"brass")
    g.badge("Rose window glass",0,-.81,3.25,1.81,"blue",18)
    for i in range(5):
        a=2*pi*i/5+pi/2
        g.ellipse("Came petal",(.79*cos(a),-1.04,3.25+.79*sin(a)),.55,.56,.12,"brass",18)
    g.turn("Reverse stamp mount",(0,0,2.84),[(.56,1.05),(1.03,1.18),(1.32,.67),(2.21,.78)],"brass",12,'Y')


def astral_key():
    key_stem(8.8,.43,[(.79,.79,2.28),(2.22,.70,1.75)],"silver")
    g.ellipse("Star chart outer hoop",(0,0,11.50),2.97,2.97,.26,"brass")
    g.ellipse("Rotating inner ring",(0,-.12,11.50),2.32,1.85,.15,"silver")
    star=[]
    for i in range(8):
        a=2*pi*i/8+pi/2
        r=(3.60 if i==0 else 2.39) if i%2==0 else .75
        star.append((r*cos(a),11.5+r*sin(a)))
    g.outline("Astral indexing star",star,-.24,.45,"blue",.11)
    g.badge("Azimuth pivot",0,-.56,11.50,.42,"gold")


def cache_key():
    key_stem(7.84,.67,[(.53,1.00,2.94),(2.03,.57,2.1),(3.0,.77,2.53)],"slate")
    poly=[(2.97*cos(pi*i/3),2.97*sin(pi*i/3)) for i in range(6)]
    aperture("Hexagonal vault bow",poly,0,10.57,.63,0,"iron")
    g.outline("Forked vault crown",[(-2.06,12.44),(-1.91,14.01),(-.86,13.03),(0,14.53),
              (.86,13.03),(1.91,14.01),(2.06,12.44),(0,11.65)],0,.91,"brass",.14)
    g.outline("Violet ward stone",[(0,8.96),(.85,10.44),(0,11.74),(-.85,10.44)],0,1.01,"purple",.11)
    g.line("Interlocking centre bridge",[(-2.64,0,10.25),(0,.17,10.40),(2.64,0,10.25)],.26,"brass")


BUILDERS={"FieldWrap":wrap,"FieldKit":fieldkit,"FocusTonic":tonic,"StoneVest":vest,"Guard_Key":guard_key,
          "Solar_Seal":solar_seal,"Pump_Valve":pump_valve,"Market_Key":market_key,"Chapel_Seal":chapel_seal,
          "Astral_Key":astral_key,"RareCache_Key":cache_key}


def build(item_id):
    BUILDERS[item_id]()
