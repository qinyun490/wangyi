"""Physical pickup props from the existing demo catalogue. All dimensions in cm."""
import math
from kit_geom import TAU, outline, rings, turn, box, line, ellipse, lens, badge, band

ITEMS = {
    'RuinsShard':'遗迹残片','SunSigil':'日轮徽记','AltarCrystal':'祭坛晶核',
    'TaxSilver':'旧税银','StarRubbing':'星图拓片','MistPearl':'雾凝珠',
    'SurveyBlade':'勘探短剑','SunMaul':'日轮战锤','ScoutBow':'探路手弩','LanternCaster':'祭灯铳',
    'StoneVest':'石纹护甲','StoneBolt':'石尖弩矢','GlowRound':'辉光弹',
    'FieldWrap':'野战绷带','FieldKit':'遗迹急救包','FocusTonic':'醒神剂',
    'Guard_Key':'守卫钥匙','Solar_Seal':'神殿日印','Pump_Valve':'水泵阀柄',
    'Market_Key':'税库铜钥','Chapel_Seal':'礼拜堂印玺','Astral_Key':'星盘钥匙',
    'RareCache_Key':'稀有宝箱钥匙（提案）',
}

def shard():
    poly=[(-6,-1),(-5,2.8),(-1.4,5.1),(3.2,4.3),(5.8,1.2),(4.4,-2.7),(.7,-3.4),(-3.1,-2.4)]
    loops=[[(x*.72,1.6,z*.70) for x,z in poly],[(x,.25,z) for x,z in poly],
           [(x*.89,-1.25,z*.85) for x,z in poly],[(x*.54-.45,-1.85,z*.55) for x,z in poly]]
    rings('Cleaved lintel fragment',loops,'limestone',.12)
    line('Broken carved chevron',[(-3.2,-1.60,.7),(-1.4,-1.95,2.1),(1.3,-1.99,1.25)],.17,'brass')
    line('Vein in the face',[(2.6,-1.64,-1),(1.5,-1.85,-.6),(.9,-1.92,-.8)],.065,'slate')

def sun_sigil():
    turn('Worn stamped bronze medallion',(0,0,0),[(-.55,4.1),(-.4,4.7),(.4,4.6),(.58,4.1)],'brass',32,'Y')
    ellipse('Raised die border',(0,-.51,0),4,4,.16,'gold')
    ray=[((2.95 if i%2==0 else 1.53)*math.sin(i*math.pi/8),(2.95 if i%2==0 else 1.53)*math.cos(i*math.pi/8)) for i in range(16)]
    outline('Eight-point plaza mark',ray,-.65,.34,'gold')
    badge('Dark central die',0,-.88,0,.88,'slate',8)
    ellipse('Reverse concentric stamp',(0,.55,0),2.6,2.6,.13,'gold')

def altar():
    lens('Amethyst prismatic core',(0,0,8),(4.6,3.3,8),'purple',7)
    for i in range(3):
        a=i*TAU/3
        lens('Basalt crystal seat '+str(i),(2.9*math.cos(a),2.2*math.sin(a),2.6),(2.1,1.6,3.1),'slate',7)
    band('Old altar binding',0,0,2.9,4.3,3.45,.36,'brass')

def tax_silver():
    for i,(x,z) in enumerate([(-2.4,1.45),(2.0,1.45),(-.2,4.15)]):
        loops=[]
        for zz,s in [(-1.2,.89),(.83,1),(1.3,.83)]:
            loops.append([(x+u*s,v*s,z+zz) for u,v in [(-2,-3.7),(-1.55,-4.1),(1.65,-4.1),(2,-3.5),(2,3.5),(1.55,4.1),(-1.65,4.1),(-2,3.5)]])
        rings('Assayed ingot '+str(i),loops,'silver',.15)
        line('Assay cartouche '+str(i),[(x-.55,-4.05,z+.3),(x+.55,-4.05,z+.3),(x+.47,-4.04,z-.29),(x-.53,-4.04,z-.29)],.09,'slate',True)
    for y in [-1.4,-.85]:
        line('Knotted red tax cord',[(-4.46,y,1),(-4.42,y,2.3),(-2.26,y,4.87),(-1.98,y,5.52),(1.56,y,5.57),(1.90,y,5.04),(4.05,y,2.47),(4.19,y,.49),(3.88,y,.09),(-4.02,y,.09)],.23,'red',True)
    for y in [-1.7,-1.16,-.67]:
        line('Lashing knot',[(-.31,y,5.58),(-.19,y+.18,5.93),(.24,y+.23,5.87),(.41,y+.05,5.52)],.20,'red')
    line('Cord tail',[(0,-1.15,5.67),(.5,-1.9,5.72),(1.2,-3.4,5.52)],.20,'red')

def star_rubbing():
    outline('Frayed parchment', [(-9,11),(9.2,10.6),(8.8,3),(9,2.5),(8.65,2.3),(9,-9),(5,-8.8),(4.7,-8.5),(4.4,-8.9),(-8.6,-9.2),(-9.25,-5),(-8.8,-4.8)],0,.16,'parchment',.04)
    # A rolled edge is one continuous spiral strip along the width.
    for edge, mirrored in [(9.9,1)]:
        loops=[]
        for x in [-8.9,-5,-1,3.8,8.9]:
            pts=[]
            for i in range(70):
                a=i/69*TAU*1.25
                r=.22+1.06*i/69
                pts.append((x,-.9+r*math.sin(a),edge+mirrored*r*math.cos(a)))
            loops.append(pts+[(x,y+.07,z) for x,y,z in reversed(pts)])
        rings('Curl of parchment',loops,'parchment')
    for seg in [[(-8.7,-4.7),(-6.8,-4.35),(-5.7,-4.41)],[(8.75,2.36),(7.6,2.21),(6.85,1.75)]]:
        line('Edge split',[(x,-.105,z) for x,z in seg],.055,'cord')
    ellipse('Charcoal sky circle',(0,-.112,.1),6.6,6.65,.065,'ink')
    stars=[(-5.1,2.7),(-2.7,1.5),(-.3,1.75),(1.7,-1.9),(4.1,-.55)]
    line('Constellation line',[(x,-.14,z) for x,z in stars],.07,'ink')
    for i,(x,z) in enumerate(stars+[(-3,-3.2),(2.8,3.4),(-.7,5.4)]):
        turn('Charcoal dot '+str(i),(x,-.14,z),[(-.03,.21),(.03,.21)],'ink',10,'Y',0)
    badge('Ink-blue wax archive seal',6,-.34,-6,1.75,'blue')
    ellipse('Pressed wax lip',(6,-.53,-6),1.32,1.32,.13,'blue')

def pearl():
    outline('Broken geode bed',[(-3.4,-1.9),(-3.6,1.2),(-1.7,3.8),(.9,5),(2.3,4.1),(3.25,1.2),(2.8,-2.1),(0,-3.2)],.9,2.1,'slate',.33)
    loops=[]
    for z,rx,ry,shift in [(-2.6,.65,.48,-.3),(-1.9,1.8,1.12,-.5),(-.5,2.15,1.45,-.4),(1.2,1.79,1.18,.05),(2.7,1.08,.85,.54),(3.9,.26,.21,.84)]:
        loops.append([(shift+rx*math.cos(TAU*i/30),-.42+ry*math.sin(TAU*i/30),z) for i in range(30)])
    rings('Milky lilac pearl',loops,'pearl',.1)
    for x,y,z,w in [(-2.4,-.45,-.95,1.1),(1.9,-.35,-1.95,.95),(-1.9,-.38,1.3,.68)]:
        lens('Natural geode edge',(x,y,z),(w,.88,w*1.4),'slate',7)

def sword():
    sections=[]
    for z,w,t in [(12,2.15,.66),(15,2.8,.72),(19,2.55,.69),(44,2.2,.54),(52,1.38,.35),(58,.08,.05)]:
        sections.append([(-w,0,z),(0,-t,z),(w,0,z),(0,t,z)])
    rings('Forged four-plane blade',sections,'silver',.025)
    outline('Downturned guard',[(-6,11.4),(-5.9,12.8),(-2.6,14.3),(2.6,14.3),(5.9,12.8),(6,11.4),(2.4,12.1),(-2.4,12.1)],0,2.6,'brass',.27)
    turn('Oval leather handgrip',(0,0,0),[(.9,1.55),(2,1.7),(10,1.5),(12.5,1.7)],'leather',12)
    for i in range(7):
        band('Bound grip',0,0,2+i*1.26,1.61,1.61,.14,'cord')
    turn('Pommel',(0,0,0),[(-1,.9),(-.3,2),(1,2.15),(2,1.35)],'brass',10)
    badge('Survey mark',0,-.77,17,.84,'brass',4)

def hammer():
    turn('Ash haft',(0,0,0),[(0,2.4),(4,2.65),(20,2.12),(75,2.28),(95,2.6),(104,2.25)],'wood',16)
    for start in [4,31]:
        turn('Leather hand wrap',(0,0,start),[(0,2.42),(.65,2.8),(14,2.65),(14.5,2.4)],'leather',16)
        for j in range(5):
            band('Grip ridge',0,0,start+1+j*2.8,2.69,2.69,.13,'cord')
    outline('Monolithic sandstone head',[(-23,86),(-20,82),(19,82),(23,85),(23,99),(19,103),(-20,103),(-23,99)],0,18,'limestone',1.6)
    for s in (-1,1):
        box('Head retaining strap',(s*10.4,0,92.55),(3.6,19.15,21.1),'brass',.66)
        for y in (-8.6,8.6):
            cheek=[(8.45,85.6),(12.3,85.6),(12,81.5),(10.3,79.9),(7.1,79.2),(5.15,77),(3.8,71.5),(2.5,71.6),(3.2,79.1),(5,81.8),(8.2,82.7)]
            outline('Curved socket cheek',[(s*x,z) for x,z in cheek],y,1.8,'brass',.50)
        box('Beaten stone striking cap',(s*21.9,0,92.4),(4.25,18.9,19.15),'ivory',1.08)
    turn('Bronze socket',(0,0,0),[(68,2.75),(69.5,3.15),(76,3.35),(80.8,4.6),(82.5,5),(84,4.8)],'brass',16)
    for s in (-1,1):
        outline('Socket bridge web',[(s*2.2,69),(s*4.4,77.1),(s*10.3,82.9),(s*10.5,85),(s*2.6,82.4)],0,16,'brass',.7)
    turn('Cross pin',(0,0,77),[(-5.7,.95),(-5.1,1.14),(5.1,1.14),(5.65,.95)],'gold',14,'Y')
    for path in [[(-20,95),(-16.4,94.5),(-15.4,92.8),(-13.1,92.2)],[(5,101),(3,98.5),(.5,97.6),(-.6,95.9),(-2.2,95.35)]]:
        line('Stone fissure',[(x,-9.015,z) for x,z in path],.10,'wood')
    outline('Inset socket for sun lozenge',[(2.8,94.8),(5.5,97),(8.2,94.8),(5.5,92.6)],-9.13,.42,'brass',.18)
    outline('Inset turquoise lozenge',[(3.25,94.8),(5.5,96.65),(7.75,94.8),(5.5,93)],-9.40,.17,'teal',.12)
    box('Haft wedge',(0,0,103.8),(4.3,3.2,2.1),'wood',.25)
    turn('Stone pommel',(0,0,0),[(-2.7,1.3),(-1.7,2.7),(.9,2.85),(1.65,2.4)],'ivory',10)

def bow():
    outline('Carved explorer tiller',[(-21,1),(-20,3),(10,3.6),(17,2.4),(17,-1.6),(2,-2.3),(-15,-3.5),(-21,-2.2)],0,4.3,'wood',.64)
    for x in [-18,-15.8,-13.6,-11.4]:
        box('Grip wrap',(x,0,-.1),(1.45,4.65,5.95),'leather',.32)
    for s in [-1,1]:
        loops=[]
        for x,y,w,h in [(11,1.7,2.2,2.4),(10.4,5.4,2.15,2.1),(8.5,10.8,1.9,1.85),(5.9,15.1,1.56,1.5),(2.3,19.1,.9,1.0)]:
            loops.append([(x+u*w,s*y,1+v*h) for u,v in [(-1,-.55),(-.65,-1),(.65,-1),(1,-.55),(1,.55),(.65,1),(-.65,1),(-1,.55)]])
        rings('Limestone bow limb',loops,'ivory',.30)
        turn('Brass nock',(2.3,s*19.1,1),[(-1.2,1.18),(.8,1.18),(1.3,.88)],'brass',12)
        line('Linen bowstring',[(2.3,s*19.15,1.7),(-1,0,2.6)],.17,'cord')
        box('Binding strap',(11,s*3.5,1.2),(5.3,1.75,5.1),'brass',.46)
    line('Sight bead',[(-1.2,-1,3),(-1.2,-1,4.4),(-1.2,1,4.4),(-1.2,1,3)],.32,'brass')

def caster():
    outline('Casting frame',[(-7,2),(-7,0),(-3,-2),(10,-2),(12,.3),(10,2.8)],0,5.8,'brass',.58)
    outline('Raked grip',[(.5,.4),(5,1),(7,-9),(3.4,-10.3),(.6,-4.5)],0,4.5,'leather',.56)
    outline('Shoulder pad',[(9.3,-.1),(14.5,-2.1),(15.3,5.9),(10.2,4.3)],0,5.5,'olive',.45)
    box('Leather butt',(15.1,0,2),(1.5,6.6,8.4),'leather',.55)
    turn('Recessed quartz emitter',(-7,0,4.8),[(-3.1,2.1),(-5.5,2.66),(-8.8,3.14),(-8.8,3.65),(-8.15,4.55),(-6.8,4.8),(-1,4.0),(1.1,4.55),(2.0,4.1)],'ivory',16,'X')
    turn('Inner emitter bed',(-10.18,0,4.8),[(-.03,2.10),(.12,2.16)],'slate',16,'X')
    lens('Light prism',(2.1,0,6.5),(3.45,2.7,4.5),'teal',6)
    for z in (2.6,10.8):
        box('Cage plate',(2.1,0,z),(8.5,6.7,1.1),'brass',.5)
    for x in [-1.55,5.75]:
        for y in [-2.8,2.8]:
            box('Cage jamb',(x,y,6.7),(.86,.9,7.9),'brass',.2)
    turn('Pressure cap',(2.1,0,11),[(0,2.4),(.6,2.55),(1.45,1.8)],'brass',8)
    line('Rounded trigger guard',[(-4,0,0),(-3.6,0,-4.2),(-1.5,0,-5.2),(2,0,-4.1)],.38,'brass')

def bolt():
    for i,(y,z) in enumerate([(-1,.95),(1,.95),(0,2.65)]):
        turn('Arrow shaft '+str(i),(0,y,z),[(-12,.54),(11,.55)],'wood',12,'X')
        sections=[]
        for x,w,t in [(-16,.08,.05),(-12.2,1.35,.5),(-11.3,.8,.54)]:
            sections.append([(x,y,z+w),(x,y+t,z),(x,y,z-w),(x,y-t,z)])
        rings('Chipped flint',sections,'slate',.06)
        for side in (-1,1):
            outline('Oxide feather',[(6,z+side*.36),(8,z+side*1.7),(11.3,z+side*2.1),(11,z+side*.3)],y,.24,'red',.08)
        for k in range(3):
            turn('Flint binding',(-11+k*.42,y,z),[(-.15,.71),(.2,.71)],'cord',12,'X')
    for x in (-1,-.44,.12):
        turn('Bundle tie',(x,0,1.65),[(-.25,1.85),(.23,1.85)],'cord',20,'X')

def glow():
    turn('Bluestone charge',(0,0,0),[(-2.6,1.23),(-1.6,1.55),(2,1.54),(2.4,1.34)],'teal',14,'X')
    for x,w in [(-2.55,1.05),(2.5,.8)]:
        turn('Ivory charge cap',(x,0,0),[(-w*.6,1.37),(-w*.36,1.72),(w*.36,1.72),(w*.6,1.42)],'ivory',14,'X')
    turn('Brass contact',(-3.24,0,0),[(-.1,.75),(.12,.92)],'brass',20,'X')
    for x in [-1.82,1.98]:
        turn('Crimped brass lip',(x,0,0),[(-.1,1.57),(.13,1.59)],'brass',20,'X')


PRIMARY = {
    'RuinsShard':shard,'SunSigil':sun_sigil,'AltarCrystal':altar,'TaxSilver':tax_silver,
    'StarRubbing':star_rubbing,'MistPearl':pearl,'SurveyBlade':sword,'SunMaul':hammer,
    'ScoutBow':bow,'LanternCaster':caster,'StoneBolt':bolt,'GlowRound':glow,
}


def build(item_id):
    if item_id in PRIMARY:
        PRIMARY[item_id]()
    else:
        from catalog_more import build as build_supply
        build_supply(item_id)
