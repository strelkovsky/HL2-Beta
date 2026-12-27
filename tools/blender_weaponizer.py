"""Two independent feed paths and an open mixing cage. Run in Blender background mode."""
import sys
sys.dont_write_bytecode=True
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from ep3_studio import *

amber=paint('Fuel',(.99,.26,.018),.18,.24,2.4)
plasma=paint('Arc',(.53,.12,1),.2,.19,3.8)
saffron=paint('Enamel',(.82,.31,.033),.34)
slate=paint('Cast housing',(.10,.125,.146),.73)
# Central pump suspended between two different feed cylinders.
box('Frame',(.62,0,.25),(3.1,1.08,1.1),dark,.18)
box('Rear cap',(1.98,0,.22),(.68,1.24,1.16),slate,.16)
box('Motor cover',(.77,0,.88),(2.81,.94,.46),saffron,.13)
box('Latch',(1.65,0,1.13),(.23,.36,.076),black,.03)
for i in range(10):
    box('Vent',(.28+i*.097,0,1.1),(.048,.64,.045),dark,.018)
for y in (-.48,.48):
    box('Rail',(.45,y,.87),(2.72,.1,.15),steel,.03)
box('Intake',(-.75,0,.32),(.6,1.24,1.37),slate,.17)
cyl('Rotor',(-1.6,0,.36),.24,1.5,steel)
for i in range(9):
    cyl('Inductor',(-1.04-i*.105,0,.36),.39,.06,copper if i%2==0 else plasma)
for x,r,w,m in [(-1.12,.52,.16,dark),(-1.98,.49,.19,dark),(-2.14,.47,.12,steel),(-2.25,.36,.11,plasma),(-2.35,.31,.14,black),(-2.44,.22,.07,pale)]:
    cyl('Mixer',(x,0,.36),r,w,m)
for i in (-1,1):
    y=.77*i
    contents=amber if i<0 else plasma
    cyl('Reservoir',(.33,y,.32),.277,1.92,contents)
    for x,r,l,m in [(-.72,.38,.27,dark),(-.49,.33,.13,copper),(-.36,.32,.034,white),(.94,.32,.04,white),(1.07,.35,.17,steel),(1.33,.38,.35,slate),(1.53,.32,.07,black),(1.62,.21,.15,saffron)]:
        cyl('Valve',(x,y,.32),r,l,m)
    for j in range(6):
        a=j*pi/3+pi/6
        cyl('Rib',(.25,y+.325*cos(a),.32+.325*sin(a)),.026,1.84,steel)
    for j in range(12):
        box('Telemetry',(-.26+j*.10,y+.288*i,.33),(.022,.02,.125 if j%3==0 else .058),dark,.005)
    hose('Feed',[(-.78,y,.32),(-1.22,y,.48),(-1.63,y*.84,.51),(-1.99,y*.61,.32)],.082,copper)
    hose('Feed return',[(1.62,y,.34),(2,y*.97,.12),(1.84,y,-.25),(-.28,y,-.24),(-.84,y*.75,-.05)],.064,black)
    box('Side guard',(.3,y*1.35,-.04),(2.04,.115,.22),slate,.048)
    for x in (-.58,1.18):
        cyl('Fastener',(x,y*1.43,-.04),.064,.06,steel,'y',n=6)
    # Each fork carries a separate small emitter. Leave the bore open.
    for j in (-1,1):
        a=pi*.25*i*j
        for x,l,m,r in [(-1.81,1.67,dark,.24),(-2.65,.78,saffron,.26),(-3.04,.17,steel,.24),(-3.15,.095,black,.19),(-3.21,.05,contents,.13)]:
            o=box('Vectoring arm',(x,.427*i,.36+.427*j),(l,.25,r),m,.04)
            o.rotation_euler[0]=a
        cyl('Pivot',(-1.28,.577*i,.36+.427*j),.135,.098,steel,'y')
        cyl('Axle',(-1.28,.636*i,.36+.427*j),.072,.062,black,'y',n=6)
box('Control block',(.98,0,-.38),(1.83,.87,.41),slate,.095)
box('Insulated grip',(1.36,0,-1.03),(.61,.59,1.38),black,.115,-.24)
for j in range(6):
    box('Grip pad',(1.27+.032*j,0,-.77-.135*j),(.63,.65,.062),slate,.025,-.24)
box('Heel',(1.52,0,-1.68),(.81,.68,.236),saffron,.066)
box('Trigger',(.86,0,-.766),(.15,.16,.41),saffron,.04,-.35)
hose('Bail',[(.24,0,-.38),(.26,0,-1),(.65,0,-1.14),(1.15,0,-1.13)],.064,steel)
box('Hand guard',(-.89,0,-.43),(1.59,.77,.32),saffron,.073)
box('Loop front',(-1.41,0,-.93),(.27,.53,1.05),steel,.07,-.32)
box('Loop back',(-.45,0,-.92),(.42,.64,1.14),black,.083,-.22)
box('Loop base',(-.81,0,-1.42),(1.23,.62,.22),slate,.06)
label('MIX   /   02',(.286,-1.103,-.041),.13,white)
label('02',(-.92,-.395,-.43),.158,black)
render('mix02')
