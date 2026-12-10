"""Rebuild the original low-poly Studio demo assets."""
import json
from math import cos, exp, pi, sin, sqrt
from pathlib import Path

root = Path(__file__).resolve().parents[1] / "samples" / "studio"
root.mkdir(parents=True, exist_ok=True)


def write_json(name, value):
    (root / name).write_text(json.dumps(value, separators=(",", ":"), indent=1) + "\n")


bones, index, vertices, triangles = [], {}, [], []


def bone(name, parent, p):
    index[name] = len(bones)
    bones.append(dict(id=name, parent=index[parent] if parent else -1, bind=p))


bone("hips", None, (0, .88, 0))
bone("spine", "hips", (0, 1.04, 0))
bone("chest", "spine", (0, 1.31, 0))
bone("neck", "chest", (0, 1.55, 0))
bone("head", "neck", (0, 1.65, 0))

for side, s in (("L", 1), ("R", -1)):
    bone("clavicle." + side, "chest", (s*.10, 1.46, 0))
    bone("upper_arm." + side, "clavicle." + side, (s*.235, 1.45, 0))
    bone("forearm." + side, "upper_arm." + side, (s*.39, 1.20, 0))
    bone("hand." + side, "forearm." + side, (s*.51, .985, 0))
    bone("thigh." + side, "hips", (s*.105, .89, 0))
    bone("shin." + side, "thigh." + side, (s*.12, .49, .012))
    bone("foot." + side, "shin." + side, (s*.126, .105, 0))


def tube(rings, palette, sides=8):
    """A strip of shared rings with smooth weights through each joint."""
    first = len(vertices)
    for center, width, depth, tilt, weights in rings:
        cx, cy, cz = center
        for i in range(sides):
            angle = (i+.5)*2*pi/sides
            x = width*cos(angle)
            p = (cx+x*cos(tilt), cy+x*sin(tilt), cz+depth*sin(angle))
            vertices.append(dict(position=[round(v, 5) for v in p], weights=[
                dict(bone=name, weight=weight) for name, weight in weights.items() if weight]))
    for j in range(len(rings)-1):
        a, b = first+j*sides, first+(j+1)*sides
        for i in range(sides):
            n = (i+1) % sides
            c = palette[min(j,len(palette)-1)]
            for inds in ((a+i,b+i,a+n),(a+n,b+i,b+n)):
                triangles.append(dict(indices=inds,color=c))
    for j in (0,len(rings)-1):
        base=first+j*sides
        for i in range(1,sides-1):
            inds=(base,base+i,base+i+1)
            triangles.append(dict(indices=inds,color=palette[min(j,len(palette)-1)]))


olive=(92,116,91)
olive_dark=(75,96,73)
denim=(56,78,94)
leather=(52,54,53)
skin=(187,136,104)
helmet=(47,69,68)

tube([
    ((0,.84,0),.20,.12,0,{"hips":1}),
    ((0,.98,0),.20,.125,0,{"hips":.65,"spine":.35}),
    ((0,1.11,0),.18,.12,0,{"spine":.8,"chest":.2}),
    ((0,1.29,0),.216,.137,0,{"spine":.25,"chest":.75}),
    ((0,1.46,0),.25,.124,0,{"chest":1}),
    ((0,1.53,0),.10,.088,0,{"chest":.65,"neck":.35}),
], [denim,olive_dark,olive,olive,olive_dark])
tube([
    ((0,1.50,0),.068,.062,0,{"neck":1}),
    ((0,1.62,.008),.089,.079,0,{"neck":.35,"head":.65}),
    ((0,1.68,.014),.112,.094,0,{"head":1}),
    ((0,1.77,.008),.116,.105,0,{"head":1}),
    ((0,1.85,0),.081,.081,0,{"head":1}),
], [skin,skin,helmet,helmet])
tube([
    ((0,1.02,-.18),.15,.071,0,{"spine":1}),
    ((0,1.32,-.185),.16,.076,0,{"spine":.15,"chest":.85}),
    ((0,1.42,-.17),.13,.06,0,{"chest":1}),
], [(121,94,65),(145,110,73)])

for side,s in (("L",1),("R",-1)):
    up=f"upper_arm.{side}"
    fore=f"forearm.{side}"
    hand=f"hand.{side}"
    thigh=f"thigh.{side}"
    shin=f"shin.{side}"
    foot=f"foot.{side}"
    tube([
      ((s*.206,1.47,0),.085,.091,s*.50,{"chest":.43,up:.57}),
      ((s*.274,1.40,0),.085,.083,s*.50,{up:.95,"chest":.05}),
      ((s*.35,1.27,0),.063,.062,s*.50,{up:.84,fore:.16}),
      ((s*.39,1.20,0),.057,.057,s*.50,{up:.50,fore:.50}),
      ((s*.43,1.13,0),.059,.055,s*.50,{up:.15,fore:.85}),
      ((s*.50,1.006,0),.043,.044,s*.50,{fore:.90,hand:.10}),
      ((s*.527,.96,.006),.048,.039,s*.50,{fore:.18,hand:.82}),
      ((s*.549,.913,.012),.033,.034,s*.50,{hand:1}),
    ], [olive_dark,olive,olive,olive,olive,leather,skin])
    tube([
      ((s*.101,.91,0),.096,.106,0,{"hips":.6,thigh:.4}),
      ((s*.114,.77,0),.098,.104,0,{thigh:.92,"hips":.08}),
      ((s*.12,.57,.011),.071,.080,0,{thigh:.88,shin:.12}),
      ((s*.12,.49,.014),.069,.075,0,{thigh:.5,shin:.5}),
      ((s*.123,.41,.002),.066,.073,0,{thigh:.12,shin:.88}),
      ((s*.125,.17,0),.050,.060,0,{shin:.90,foot:.10}),
      ((s*.126,.10,.034),.067,.093,0,{shin:.18,foot:.82}),
      ((s*.126,.025,.045),.068,.105,0,{foot:1}),
    ], [denim,denim,denim,(62,84,99),denim,leather,leather])

write_json("body.rig.json", dict(schemaVersion=1,bones=bones,vertices=vertices,triangles=triangles))

materials={
 "wall":(.56,.44,.32),"roof":(.30,.34,.33),"floor":(.40,.38,.34),
 "door":(.26,.32,.27),"trunk":(.36,.30,.21),"leaves":(.30,.43,.29),
 "leaves2":(.43,.55,.35),"rock":(.49,.51,.50),"drum":(.31,.46,.49),
 "rim":(.21,.30,.33),"glass":(.38,.57,.62),
}
(root/"valley.mtl").write_text("".join(f"newmtl {key}\nKd {r} {g} {b}\n" for key,(r,g,b) in materials.items()))


class Obj:
    def __init__(self):
        self.lines=["mtllib valley.mtl"]
        self.count=0

    def shape(self, vertices, faces, name):
        self.lines.extend(f"v {x:.4f} {y:.4f} {z:.4f}" for x,y,z in vertices)
        self.lines.append(f"usemtl {name}")
        for f in faces:
            self.lines.append("f "+" ".join(str(i+1+self.count) for i in f))
        self.count+=len(vertices)

    def box(self,x,y,z,w,h,d,mat):
        self.shape([(x+a*w,y+b*h,z+c*d) for c in (0,1) for b in (0,1) for a in (0,1)],
                   [(0,2,3,1),(4,5,7,6),(0,4,6,2),(1,3,7,5),(2,6,7,3),(0,1,5,4)],mat)

    def cone(self,y,top,radius,mat,count=7):
        ring=[(radius*cos(i*2*pi/count),y,radius*sin(i*2*pi/count)) for i in range(count)]
        self.shape(ring+[(0,top,0)],[(i,count,(i+1)%count) for i in range(count)]+[tuple(range(count))],mat)

    def save(self,name):
        (root/name).write_text("\n".join(self.lines)+"\n")


o=Obj()
o.box(-2.4,0,-1.6,4.8,.2,3.2,"floor")
o.box(-2.3,.2,-1.5,4.6,2.70,3,"wall")
o.shape([(-2.6,2.75,-1.76),(2.6,2.75,-1.76),(0,3.95,-1.76),
         (-2.6,2.75,1.76),(2.6,2.75,1.76),(0,3.95,1.76)],
        [(0,3,5,2),(2,5,4,1),(0,2,1),(3,4,5)],"roof")
o.box(-.43,.2,1.51,.85,1.85,.04,"door")
o.box(.94,1.24,1.52,.85,.7,.04,"glass")
o.box(-1.75,1.24,1.52,.85,.7,.04,"glass")
o.save("cabin.obj")
o=Obj()
o.box(-.14,0,-.14,.28,2.5,.28,"trunk")
o.cone(.9,2.8,1.0,"leaves")
o.cone(1.62,3.55,.82,"leaves")
o.cone(2.34,4.11,.58,"leaves2")
o.save("pine.obj")
o=Obj()
o.shape([(-.6,0,-.32),(.55,0,-.5),(.53,0,.36),(-.43,0,.45),(-.3,.42,-.22),
         (.31,.51,-.17),(.22,.34,.32),(-.28,.28,.25)],
        [(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7),(4,5,6,7),(3,2,1,0)],"rock")
o.save("rock.obj")
o=Obj()
o.box(-.36,0,-.34,.72,.93,.68,"drum")
o.box(-.39,.81,-.37,.78,.09,.74,"rim")
o.box(-.39,.13,-.37,.78,.09,.74,"rim")
o.save("cache.obj")

n=33
step=1.5
origin=-(n-1)*step/2
heights=[]
for z in range(n):
    for x in range(n):
        wx,wz=origin+step*x,origin+step*z
        roll=.50*sin(wx*.18)*cos(wz*.16)+.34*cos(wx*.28+wz*.23)
        hill=3.4*exp(-((wx+11)**2+(wz+8)**2)/82)+2.1*exp(-((wx-8)**2+(wz+12)**2)/84)
        leveled=min(1,(abs(wx)*.18+abs(wz)*.07))
        heights.append(round((roll+hill)*leveled-.39,3))


def entity(id, label, asset, x, z, yaw=0, scale=1):
    return dict(id=id,label=label,asset=asset,position=[x,0,z],rotation=[0,yaw,0],scale=scale)


entities=[
    entity("survivor","Batedor","@character",0,0,-12),
    entity("cabin","Posto de campo","cabin.obj",-4,-5,-18),
    entity("supply","Caixa de suprimentos","cache.obj",2.5,-2,16),
    entity("rock.near","Afloramento","rock.obj",3,2,-20,1.05),
]
for i,(x,z,size) in enumerate([(-5,-1,1.15),(-8,-4,1.4),(-8,-8,1.05),(-9,-11,1.25),
                                (5,-5,1.25),(6,-9,1.5),(9,-7,1.15),(8,-3,1.25),
                                (3,-11,.9),(-12,-7,1.2),(-3,-11,1.18),(1,-15,1.45)]):
    entities.append(entity(f"pine.{i+1:02}",f"Pinheiro {i+1:02}","pine.obj",x,z,i*23%180,size))
for i,(x,z,size) in enumerate([(-4,2,1.15),(-6,-1,1.5),(4,-4,.8),(3,-6,1.35),(-9,-6,1.4)]):
    entities.append(entity(f"rock.{i+1:02}",f"Rocha {i+1:02}","rock.obj",x,z,17,size))

write_json("scene.json",dict(schemaVersion=1,id="linha-do-vale-3d",rig="body.rig.json",
    terrain=dict(size=n,spacing=step,origin=origin,heights=heights),
    entities=entities,pose={},weightOverrides=[]))
