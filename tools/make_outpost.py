"""Build the playable ranger station using the 0.4 valley as its surroundings."""
import json
import shutil
from math import exp
from pathlib import Path

samples = Path(__file__).resolve().parents[1]/"samples"
source,out=samples/"valley",samples/"outpost"
out.mkdir(exist_ok=True)
for item in source.iterdir():
    if item.is_file() and item.name!="scene.json":
        shutil.copyfile(item,out/item.name)


class Model:
    def __init__(self):
        self.rows=["mtllib valley.mtl"]
        self.count=0

    def mesh(self,p,faces,material):
        self.rows.extend(f"v {x:.3f} {y:.3f} {z:.3f}" for x,y,z in p)
        self.rows.append("usemtl "+material)
        self.rows.extend("f "+" ".join(str(i+self.count+1) for i in seq) for seq in faces)
        self.count+=len(p)

    def box(self,x,y,z,w,h,d,mat):
        v=[(x+a*w,y+b*h,z+c*d) for c in (0,1) for b in (0,1) for a in (0,1)]
        self.mesh(v,[(0,2,3,1),(4,5,7,6),(0,4,6,2),(1,3,7,5),(2,6,7,3),(0,1,5,4)],mat)

    def save(self,name):
        (out/name).write_text("\n".join(self.rows)+"\n")


with (out/"valley.mtl").open("a") as f:
    f.write("\nnewmtl lanterna\nKd 0.96 0.75 0.32\nnewmtl mapa\nKd 0.78 0.70 0.54\n"
            "newmtl tecido\nKd 0.38 0.46 0.39\nnewmtl painel\nKd 0.31 0.49 0.49\n")

m=Model()
m.box(-2.88,-.12,-1.88,5.76,.16,3.8,"pedra")
for i in range(16):
    m.box(-2.80,.041,-1.79+i*.227,5.60,.04,.222,("cedro","pinho","serragem")[i%3])
# The walls, their openings and their proxies are separate. The front doorway remains open.
for i in range(14):
    h=.08+i*.197
    wood=("cedro","pinho","serragem","cedro")[i%4]
    m.box(-2.8,h,-1.8,5.6,.195,.15,wood)
    if 5<=i<=8:
        m.box(-2.8,h,-1.66,.15,.195,1.10,wood)
        m.box(-2.8,h,.42,.15,.195,1.39,wood)
    else:
        m.box(-2.8,h,-1.66,.15,.195,3.47,wood)
    m.box(2.65,h,-1.66,.15,.195,3.47,wood)
    if i>=11:
        m.box(-2.8,h,1.69,5.6,.195,.13,wood)
    else:
        for a,b in [(-2.8,-.67),(.67,2.8)]:
            if 5<=i<=8:
                mid=(a+b)*.5
                m.box(a,h,1.69,mid-a-.43,.195,.13,wood)
                m.box(mid+.43,h,1.69,b-mid-.43,.195,.13,wood)
            else:
                m.box(a,h,1.69,b-a,.195,.13,wood)
for x in (-2.84,2.66,-.75,.67):
    m.box(x,.08,1.65,.10 if abs(x)<1 else .17,2.72,.22,"quina")
for x in (-2.165,1.305):
    m.box(x,1.01,1.65,.86,.10,.21,"quina")
    m.box(x,1.71,1.65,.86,.10,.21,"quina")
    m.box(x+.42,1.08,1.73,.047,.62,.10,"creme")
    m.box(x,1.41,1.73,.86,.042,.10,"creme")
roof=[(-3.15,2.81,-2.15),(3.15,2.81,-2.15),(0,4.12,-2.15),
      (-3.15,2.81,2.15),(3.15,2.81,2.15),(0,4.12,2.15)]
m.mesh(roof,[(0,3,5,2),(2,5,4,1),(0,2,1),(3,4,5)],"telha")
for j in range(1,15):
    z=-2.12+j*.288
    m.mesh([(-3.14,2.83,z),(0,4.144,z),(3.14,2.83,z),
            (-3.14,2.83,z+.028),(0,4.144,z+.028),(3.14,2.83,z+.028)],
           [(0,1,4,3),(1,2,5,4)],"ferro")
m.box(-1.52,3.48,-.98,.37,1.08,.43,"ferrugem")
m.box(-1.57,4.53,-1.03,.48,.105,.53,"ferro")
m.box(-1.0,-.10,1.80,2.0,.17,1.03,"pedra")
m.box(-.8,-.08,2.83,1.6,.105,.48,"cedro")
m.box(-1.30,2.41,1.87,2.60,.23,.042,"quina")
m.box(-1.21,2.46,1.92,2.42,.13,.025,"placa")
for x in (-.96,-.34,.34,.97):
    m.box(x,2.51,1.952,.23,.045,.017,"quina")
# Map hung behind the workbench and a framed opening on the west wall.
m.box(-2.23,1.39,-1.636,1.63,.88,.045,"quina")
m.box(-2.16,1.455,-1.584,1.49,.747,.017,"mapa")
for i in range(8):
    for j in range(3):
        if (i*7+j*3)%5==1:
            continue
        x=-2.08+i*.165
        y=1.57+j*.176+((i*13+j*3)%5)*.015
        m.box(x,y,-1.563,.125,.013,.01,"tinta" if j!=1 else "ferrugem")
for y in (1.04,1.69):
    m.box(-2.825,y,-.58,.25,.066,1.03,"quina")
m.box(-2.823,1.103,-.102,.228,.605,.058,"creme")
m.box(-2.812,1.373,-.57,.225,.04,1.0,"creme")
m.save("estacao.obj")

m=Model()
for i in range(8):
    m.box(.006+i*.161,.08,-.056,.158,2.16,.112,("pinho","cedro","serragem")[i%3])
for y in (.27,1.83):
    m.box(.014,y,-.083,1.255,.11,.169,"quina")
m.box(1.04,.97,.063,.117,.07,.073,"ferro")
m.box(1.04,.97,-.139,.117,.07,.073,"ferro")
m.save("porta.obj")

m=Model()
m.box(-.74,.77,-.31,1.48,.088,.62,"serragem")
for x in (-.66,.53):
    for z in (-.24,.16):
        m.box(x,.01,z,.11,.77,.09,"quina")
m.box(-.58,.55,-.25,1.16,.077,.47,"cedro")
m.box(.29,.86,-.17,.27,.15,.26,"painel")
m.box(-.43,.864,-.16,.45,.013,.29,"mapa")
for z in (-.084,.002,.062):
    m.box(-.37,.879,z,.26,.006,.018,"tinta")
m.save("bancada.obj")

m=Model()
for x in (-.54,.45):
    m.box(x,.0,-.25,.09,1.79,.47,"quina")
for y in (.15,.62,1.08,1.55):
    m.box(-.54,y,-.25,1.08,.065,.47,"cedro")
m.box(-.43,.70,-.17,.49,.23,.32,"caixa")
m.box(.17,1.15,-.18,.24,.19,.23,"ferro")
m.box(-.35,1.62,-.17,.59,.12,.27,"tecido")
m.save("prateleira.obj")

m=Model()
m.box(-.17,-.13,-.14,.34,.055,.28,"ferro")
m.box(-.125,-.074,-.102,.25,.185,.204,"lanterna")
m.box(-.17,.105,-.14,.34,.056,.28,"quina")
m.box(-.03,.16,-.036,.06,.28,.072,"ferro")
m.save("luz.obj")

m=Model()
m.box(-.48,.05,-.65,.96,.30,1.30,"quina")
m.box(-.44,.36,-.58,.88,.18,1.20,"tecido")
m.box(-.34,.55,-.48,.68,.12,.34,"creme")
m.save("cama.obj")

scene=json.loads((source/"scene.json").read_text())
scene["id"]="posto-florestal-05"
t=scene["terrain"]
for i,raw in enumerate(t["heights"]):
    x=t["origin"]+(i%t["size"])*t["spacing"]
    z=t["origin"]+(i//t["size"])*t["spacing"]
    # Mantém o piso sem interseção com o terreno e suaviza a borda da fundação.
    dx=max(0,abs(x+4.30)-3.4)
    dz=max(0,abs(z+5.52)-2.65)
    weight=exp(-(dx*dx+dz*dz)*.66)
    t["heights"][i]=round(raw*(1-weight)+.12*weight,3)


def e(id,label,asset,x,z,y=0,yaw=0,solid=False,**fields):
    return dict(id=id,label=label,asset=asset,position=[x,y,z],rotation=[0,yaw,0],
                scale=1,solid=solid,**fields)


def box(lo,hi):
    return dict(min=lo,max=hi)


walls=[
    box([-2.8,0,-1.8],[2.8,2.86,-1.64]),
    box([-2.8,0,-1.64],[-2.64,2.86,1.82]),
    box([2.64,0,-1.64],[2.8,2.86,1.82]),
    box([-2.8,0,1.66],[-.66,2.21,1.82]),
    box([.66,0,1.66],[2.8,2.21,1.82]),
    box([-2.8,2.21,1.66],[2.8,2.86,1.82]),
]
exclude={"cabin","survivor","supply","radio","grass.14","pine.01","rock.03","grass.08"}
scene["entities"]=[e("survivor","Batedor","@character",-4.30,-.45,yaw=180),
    e("cabin","Posto florestal","estacao.obj",-4.30,-5.52,solid=True,collisionBoxes=walls),
    e("door","Porta da estacao","porta.obj",-4.95,-3.73,solid=True,interaction="door",swing=91,
      collisionBoxes=[box([0,.02,-.086],[1.30,2.24,.086])]),
    e("bench","Bancada de mapas","bancada.obj",-5.57,-6.55,solid=True),
    e("shelf","Estante","prateleira.obj",-2.28,-6.37,yaw=-90,solid=True),
    e("bunk","Leito de campanha","cama.obj",-2.43,-4.59,solid=True),
    e("pendant","Lanterna do posto","luz.obj",-4.40,-5.80,y=2.36,light=dict(radius=5,power=.70,color=[255,194,103])),
    e("supply.1","Suprimentos da estacao","suprimentos.obj",-4.31,-6.61,interaction="supply"),
    e("radio","Radio da trilha","radio.obj",-1.47,-1.72,interaction="radio"),
]+[item for item in scene["entities"] if item["id"] not in exclude]
(out/"scene.json").write_text(json.dumps(scene,indent=1)+"\n")
