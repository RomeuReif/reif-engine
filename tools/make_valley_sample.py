"""Generate the expanded Valley scene and its original meshes."""
import json
from math import cos, exp, pi, sin
from pathlib import Path

samples = Path(__file__).resolve().parents[1] / "samples"
base = samples / "studio"
out = samples / "valley"
out.mkdir(exist_ok=True)


def save(name, data):
    (out / name).write_text(json.dumps(data, ensure_ascii=True, indent=1) + "\n")


class Obj:
    def __init__(self):
        self.lines = ["mtllib valley.mtl"]
        self.vertices = 0

    def mesh(self, points, faces, material):
        self.lines.extend(f"v {x:.3f} {y:.3f} {z:.3f}" for x, y, z in points)
        self.lines.append("usemtl " + material)
        self.lines.extend("f " + " ".join(str(i + self.vertices + 1) for i in face) for face in faces)
        self.vertices += len(points)

    def box(self, x, y, z, w, h, d, material):
        corners = [(x+a*w, y+b*h, z+c*d) for c in (0,1) for b in (0,1) for a in (0,1)]
        self.mesh(corners, [(0,2,3,1),(4,5,7,6),(0,4,6,2),(1,3,7,5),(2,6,7,3),(0,1,5,4)], material)

    def rings(self, rings, material, sides=8):
        points = [(dx + cos(a*2*pi/sides)*r, y, dz+sin(a*2*pi/sides)*r)
                  for y, r, dx, dz in rings for a in range(sides)]
        faces = []
        for j in range(len(rings)-1):
            a,b=j*sides,(j+1)*sides
            faces.extend((a+i, a+(i+1)%sides, b+(i+1)%sides, b+i) for i in range(sides))
        faces.extend([tuple(range(sides)), tuple(range(len(points)-sides,len(points)))])
        self.mesh(points, faces, material)

    def write(self, name):
        (out / name).write_text("\n".join(self.lines)+"\n")


materials = {
    "pinho":(.45,.29,.19), "serragem":(.56,.39,.25), "cedro":(.50,.33,.21),
    "quina":(.33,.24,.19), "telha":(.32,.37,.36), "ferro":(.41,.46,.44),
    "ferrugem":(.47,.31,.25), "fuste":(.27,.23,.17), "pedra":(.46,.47,.45),
    "folha":(.27,.38,.30), "folha2":(.35,.45,.32), "folha3":(.41,.49,.34),
    "vidro":(.32,.48,.49), "creme":(.69,.62,.46), "tinta":(.27,.34,.32),
    "caixa":(.37,.46,.38), "placa":(.84,.68,.35), "agua":(.29,.47,.51),
}
(out / "valley.mtl").write_text("".join(f"newmtl {key}\nKd {r} {g} {b}\n" for key,(r,g,b) in materials.items()))

o = Obj()
o.box(-2.9,0,-1.9,5.8,.24,3.8,"pedra")
for i in range(14):
    o.box(-2.8,.24+i*.19,-1.8,5.6,.188,3.6,("pinho","cedro","serragem","cedro")[i%4])
for x in (-2.84,2.65):
    for z in (-1.83,1.66):
        o.box(x,.22,z,.19,2.74,.19,"quina")
roof=[(-3.2,2.86,-2.05),(3.2,2.86,-2.05),(0,4.18,-2.05),
      (-3.2,2.86,2.05),(3.2,2.86,2.05),(0,4.18,2.05)]
o.mesh(roof,[(0,3,5,2),(2,5,4,1),(0,2,1),(3,4,5)],"telha")
for j in range(1,15):
    z=-2.05+j*.285
    o.mesh([(-3.16,2.9,z),(0,4.205,z),(3.16,2.9,z),
            (-3.16,2.9,z+.028),(0,4.205,z+.028),(3.16,2.9,z+.028)],
           [(0,1,4,3),(1,2,5,4)],"ferro")
o.box(1.56,3.56,-1.1,.38,1.06,.42,"ferrugem")
o.box(1.51,4.57,-1.15,.48,.10,.52,"ferro")
o.box(-.53,.24,1.81,1.06,2.05,.08,"quina")
o.box(-.43,.28,1.89,.86,1.90,.04,"tinta")
o.box(.28,1.16,1.94,.12,.07,.05,"ferro")
for x in (-2.1,1.25):
    o.box(x,.99,1.81,1.,1.02,.09,"quina")
    o.box(x+.08,1.07,1.91,.84,.86,.025,"vidro")
    o.box(x+.47,1.06,1.94,.06,.88,.02,"creme")
    o.box(x+.06,1.47,1.94,.9,.06,.02,"creme")
o.box(-1.24,.05,1.88,2.5,.19,1.21,"pedra")
o.box(-1.16,.14,1.91,2.3,.14,.91,"quina")
o.box(-.82,.04,2.79,1.64,.15,.35,"cedro")
o.write("posto.obj")

o=Obj()
o.rings([(0,.17,0,0),(1.9,.10,.02,0),(4.8,.036,.09,0)],"fuste")
for i in range(5):
    y=1.05+i*.63
    r=1.26-i*.16
    o.rings([(y-.22,.38*r,.01,0),(y,r,.03,-.035),
             (y+.39,.68*r,.052,.025),(y+1.11,.07*r,.095,0)],
            ("folha","folha2","folha","folha2","folha3")[i],7)
o.write("pinheiro.obj")

o=Obj()
o.rings([(0,.55,0,0),(.19,.70,.035,0),(.57,.48,.096,-.07),(.69,.28,.04,.02)],"pedra",7)
o.write("rocha.obj")

o=Obj()
o.box(-.55,0,-.4,1.10,.64,.8,"caixa")
o.box(-.57,.61,-.42,1.14,.083,.84,"tinta")
for x in (-.45,.38):
    o.box(x,.01,.41,.09,.65,.036,"ferro")
o.box(-.14,.48,.452,.28,.12,.018,"placa")
o.write("suprimentos.obj")

o=Obj()
o.box(-.04,0,-.04,.08,2.64,.08,"quina")
o.box(-.48,1.63,-.07,.96,.42,.15,"pinho")
o.box(-.42,1.70,.084,.83,.28,.039,"placa")
for x in (-.27,.05):
    o.box(x,1.77,.128,.17,.035,.013,"quina")
o.write("placa.obj")

o=Obj()
for x in (-1.5,0,1.5):
    o.box(x,.0,-.07,.11,1.17,.14,"quina")
for y in (.42,.87):
    o.box(-1.51,y,-.13,3.11,.12,.25,"cedro")
o.write("cerca.obj")

o=Obj()
o.box(-.065,0,-.065,.13,4.65,.13,"ferro")
for y in (3.27,3.92,4.49):
    o.box(-.61,y,-.05,1.22,.062,.10,"ferro")
o.box(-.26,1.62,-.18,.52,.66,.36,"ferrugem")
o.write("radio.obj")

o=Obj()
for i in range(5):
    x=cos(i*2.4)*.28
    z=sin(i*2.4)*.26
    r=.10+(i%3)*.026
    o.rings([(.05,.67*r,x,z),(.17,r,x+.04,z),
             (.43+(i%3)*.06,.28*r,x+.07,z)],"folha3" if i==1 else "folha2",5)
o.write("vegetacao.obj")

rig=json.loads((base/"body.rig.json").read_text())
joint={name["id"]: i for i,name in enumerate(rig["bones"])}


def joint_at(name,parent,p):
    joint[name]=len(rig["bones"])
    rig["bones"].append(dict(id=name,parent=joint[parent],bind=p))


def add_box(center, size, bone, color):
    px,py,pz=center
    sx,sy,sz=size
    base_index=len(rig["vertices"])
    for c in (-.5,.5):
        for b in (-.5,.5):
            for a in (-.5,.5):
                rig["vertices"].append({"position":[round(px+a*sx,5),round(py+b*sy,5),round(pz+c*sz,5)],
                                        "weights":[{"bone":bone,"weight":1}]})
    for a,b,c,d in [(0,2,3,1),(4,5,7,6),(0,4,6,2),(1,3,7,5),(2,6,7,3),(0,1,5,4)]:
        for f in ((a,b,c),(a,c,d)):
            rig["triangles"].append({"indices":[base_index+i for i in f],"color":color})


for side,s in (("L",1),("R",-1)):
    # Mantém os pesos do cotovelo anteriores. Acrescenta dedos curtos e ponta da bota.
    names=[("thumb",(.531,.968,.039)),("fingers",(.554,.918,.016)),
           ("toe",(.126,.069,.102))]
    for kind,p in names:
        point=(s*p[0],p[1],p[2])
        parent=("foot" if kind=="toe" else "hand")+"."+side
        name=kind+"."+side
        joint_at(name,parent,point)
        size=(.108,.067,.098) if kind=="toe" else (.026,.053,.027)
        offset=(point[0],point[1]-(.026 if kind!="toe" else .008),point[2]+(.031 if kind=="toe" else .013))
        add_box(offset,size,name,(48,53,49) if kind=="toe" else (79,69,54))
    add_box((s*.151,1.323,.126),(.042,.31,.025),"chest",(145,115,73))
    add_box((s*.178,1.112,.124),(.10,.114,.04),"spine",(75,87,63))
    add_box((s*.119,.497,.072),(.102,.112,.046),"shin."+side,(78,86,77))

add_box((0,1.736,.100),(.19,.018,.105),"head",(62,83,71))
add_box((0,1.657,.101),(.130,.049,.027),"head",(82,92,78))
add_box((0,.985,.137),(.306,.038,.026),"hips",(65,68,55))
add_box((0,.988,.16),(.045,.034,.025),"hips",(149,139,101))
add_box((0,1.2,-.267),(.213,.24,.079),"chest",(133,109,68))
save("batedor.rig.json",rig)

n=65
step=1.25
origin=-40
heights=[]
for iz in range(n):
    for ix in range(n):
        x,z=origin+ix*step,origin+iz*step
        valley=abs(x+2.6*sin(z*.11))
        mound=2.4*exp(-((x+13)**2+(z+13)**2)/210)+3.4*exp(-((x-14)**2+(z+22)**2)/240)
        distant=7.5*exp(-((x+28)**2+(z+33)**2)/130)+8.2*exp(-((x-26)**2+(z+39)**2)/150)
        roll=.43*sin(x*.3+z*.23)+.29*cos(z*.29-x*.21)+.22*sin(x*.37)*cos(z*.61)
        shelf=min(1,(valley*.17+abs(z)*.025))
        heights.append(round((roll+mound)*shelf+distant-.48,3))


def entity(id,label,asset,x,z,yaw=0,scale=1,y=0):
    return dict(id=id,label=label,asset=asset,position=[x,y,z],rotation=[0,yaw,0],scale=scale,
                solid=asset in {"posto.obj","cerca.obj","rocha.obj","suprimentos.obj","radio.obj"})


entities=[
    entity("survivor","Batedor","@character",0,.1,-16),
    entity("cabin","Posto florestal","posto.obj",-4.7,-5.3,-13),
    entity("supply","Caixa de suprimentos","suprimentos.obj",1.9,-1.3,19),
    entity("notice","Sinal de trilha","placa.obj",3.25,-3.25,12),
    entity("fence.1","Cerca da trilha","cerca.obj",4.27,-6.2,20),
    entity("fence.2","Cerca do mirante","cerca.obj",7.08,-7.2,20),
    entity("radio","Estacao de radio","radio.obj",.15,-15.2,0,1.5),
    entity("rocks.near","Rocha da trilha","rocha.obj",3.2,2.3,-23,1.16),
]
for i,(x,z,s) in enumerate([(-6,-1,1.19),(5,-2.5,1.21),(-9,-7,1.43),(-11,-10,1.12),(-9,-13,1.05),
    (-5,-12,.82),(5,-7,1.3),(8,-7,1.31),(10,-9.4,1.12),(5.5,-13,1.2),(9,-15,1.25),(-13,-14,1.43),
    (-8,-18,1.31),(-12,-21,1.15),(-4,-21,1.27),(-5,-26,1.13),(7,-19,1.58),(11,-21,1.5),
    (15,-23,1.44),(15,-28,1.37),(-13,-24,1.4),(-17,-23,1.5),(-17,-28,1.3),(20,-32,1.25),
    (9,-28,1.24),(-9,-26,1.41),(-21,-34,1.4),(-17,-32,1.2),(12,-34,1.31),(19,-37,1.4)]):
    entities.append(entity(f"pine.{i+1:02d}",f"Pinheiro {i+1:02d}","pinheiro.obj",x,z,i*36%180,s))
for i,(x,z,s) in enumerate([(-3,2,.9),(-4.3,3,.58),(-5,1,.91),(2.45,3.1,.59),(3.7,1.2,.58),(4.6,-4,1.11),
    (6,-11,1.35),(-2,-8,.85),(-11,-8,.75),(-6,-14,1.25),(9,-10,1.37),(-15,-21,1.25)]):
    entities.append(entity(f"rock.{i+1:02d}",f"Rocha {i+1:02d}","rocha.obj",x,z,-15*i%180,s))
for i,(x,z,s) in enumerate([(-2.3,.6,.67),(-1.7,1.5,.66),(2.5,1.0,.69),(3.8,.9,1.03),(-3.4,2.8,.77),
    (4.6,-2,.86),(2.8,-3.6,1.12),(-3,-4,.74),(-2.6,-8,.77),(2.5,-10,1.2),
    (8.5,-4,1.45),(5.5,-6,.75),(-4.9,-2,1.24),(-8,-4,1.18),(-8,-8,1.26)]):
    entities.append(entity(f"grass.{i+1:02d}",f"Vegetacao {i+1:02d}","vegetacao.obj",x,z,17*i%180,s))

save("scene.json",dict(schemaVersion=1,id="posto-do-vale",rig="batedor.rig.json",
     terrain=dict(size=n,spacing=step,origin=origin,heights=heights),
     entities=entities,pose={},weightOverrides=[]))
