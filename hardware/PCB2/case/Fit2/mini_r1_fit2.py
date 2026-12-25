"""Mini R1 revision 2. Print the base only to reuse the first edition lid.
Run with FreeCAD 1.0's Python. Dimensions are in millimetres.
The origin is the left corner of the board's USB edge on the outside floor.
The STEP contains the revised tray in its relaxed state, ready to edit.
"""
from pathlib import Path

import FreeCAD as App
import Part, MeshPart
V = App.Vector
out = Path(__file__).resolve().parent
# Allowances are per side. The clip section is dimensioned from the front edge.
gap = 0.35
bottom, seat, pcb_t, hold = 1.4, 7.40, 1.6, 0.00
joint, ceiling, roof = 9.0, 15.4, 16.8
x0, x1, y0, y1 = -3.25, 56.35, -2.35, 32.35
clip_x = (4.2, 49.8)
tooth_y = -1.80     # y0 + 0.55 retention
tab_t = 1.30
stem = y0 - 0.25
tab_w = 5.8
locate = 0.20
def box(xa,xb,ya,yb,za,zb):
    return Part.makeBox(xb-xa, yb-ya, zb-za, V(xa,ya,za))
def cyl(x,y,z,h,r):
    return Part.makeCylinder(r,h,V(x,y,z))
def prism(pts,vec):
    p = [V(*a) for a in pts]
    return Part.Face(Part.makePolygon(p+[p[0]])).extrude(V(*vec))
def along_x(xa,xb,yz):
    return prism([(xa,y,z) for y,z in yz],(xb-xa,0,0))
def along_z(xy,za,zb):
    return prism([(x,y,za) for x,y in xy],(0,0,zb-za))
def rect(xa,xb,ya,yb,za,zb,r):
    b=box(xa,xb,ya,yb,za,zb)
    return b.makeFillet(r,[e for e in b.Edges if e.BoundBox.ZLength > zb-za-.001])
def end_chamfer(s,z,h):
    edges=[e for e in s.Edges if abs(e.BoundBox.ZMax-z)<1e-5 and abs(e.BoundBox.ZMin-z)<1e-5]
    return s.makeChamfer(h,edges)
def pair(obj):
    return [obj,obj.mirror(V(0,15,0),V(0,1,0))]
def join(s,features):
    return s.multiFuse(features).removeSplitter()
def cut(s,tools):
    return s.cut(tuple(tools)).removeSplitter()
def racetrack(xa,xb,y,z0,z1,r):
    return join(box(xa,xb,y-r,y+r,z0,z1), [cyl(x,y,z0,z1-z0,r) for x in (xa,xb)])
def clean(s):
    s=s.removeSplitter()
    assert s.isValid() and len(s.Solids)==1 and s.Volume>0, 'solid check failed'
    return s.Solids[0]
# Each lid stop bears on a bare edge of the PCB, directly above a support.
stops=[
    (1.35,6.8, -0.64,1.04), (40.65,44.15, -0.64,0.60),
    (-0.65,2.8, 26.2,29.3), (22.4,25.05, 28.35,30.65),
    (51.05,54.65, 23.65,26.3)
]

# The 0.16 mm seam gap lets the lid settle onto the board even with
# small thickness variations. Lower latch ramps put the old clips in tension.
rim=8.84
pocket_drop=.38
datum=.10
projection=.36
# Four spring blades, two along each axis. All flex in the XY plane.
blade_w=3.8
blade_t=.88
blade_inner=.04
clear_width=.66
rear_gap=.70
stations=(('N',10.8),('N',40.35),('E',6.1),('E',18.85))
def edge_prism(side,station,width,profile):
    lo,hi=station-width/2,station+width/2
    if side=='N':return along_x(lo,hi,[(30+u,z) for u,z in profile])
    return prism([(54+u,lo,z) for u,z in profile],(0,hi-lo,0))
def blade(side,c,bend=0):
    # A 0.40 mm ramp below the nose and a 0.72 mm entry chamfer
    # leave room for a square-edged board to spread the blades on insertion.
    # bend is only used in the clearance test and is zero in printable parts.
    wall=blade_inner+blade_t
    def shift(z):
        f=max((z-bottom)/(seat-bottom),0.)
        return bend*(f*f*(3-f)/2 if f<1 else 1+1.5*(f-1))
    levels=[bottom-.10,bottom,3.,4.6,6.2,6.91,7.35,seat,8.04,rim]
    def inner(z):
        if z<6.91:return blade_inner
        if z<7.35:return blade_inner-(projection+blade_inner)*(z-6.91)/.44
        if z<8.04:return -projection
        return -projection+(.72*(z-8.04)/.80)
    section=[(inner(z)+shift(z),z) for z in levels]+[(wall+shift(z),z) for z in reversed(levels)]
    # Remove redundant collinear vertices in the production section.
    if not bend:
        section=[(blade_inner,bottom-.10),(blade_inner,6.91),
                 (-projection,7.35),(-projection,8.04),(.72-projection,rim),
                 (wall,rim),(wall,bottom-.10)]
    return edge_prism(side,c,blade_w,section)
def make_base(bend=0):
    outer=end_chamfer(rect(x0,x1,y0,y1,0,rim,2.45),0,.40)
    inner=rect(-gap,54+gap,-gap,30+gap,bottom,joint+1,.74)
    b=outer.cut(inner)
    # Relieve the four internal corners for square-cut FR4 and rounded FDM paths.
    b=cut(b,[cyl(x,y,bottom,joint-bottom+1,.70)
          for x in (-.12,54.12) for y in (-.12,30.12)])
    # Clearance for U2's antenna end. A vertical slot takes an attached pigtail.
    b=cut(b,[
        box(-1.70,0.5,7.75,25.35,bottom,joint+1),
        rect(x0-1,0.65,19.15,24.65,2.25,joint+1,.44),
        box(8.30,23.70,y0-1,0.3,5.4,joint+1)
    ])
    # Extra support near the servo rail and USB, clear of all solder joints.
    pads=stops+[
        (8.35,10.0,0.0,3.55),(40.0,45.0,0.0,6.8),
        (53.46,54.55,1.0,23.85),(46.9,53.55,-0.55,0.83),
        (25.85,29.1,11.25,15.25)
    ]
    b=join(b,[box(*p,bottom-.12,seat) for p in pads])
    # Sloping detent pockets have their own 45 degree roof.
    pockets=[]
    rails=[]
    d=tab_w/2
    for x in clip_x:
        pockets+=pair(along_x(x-d-.36,x+d+.36,
             [(-3.0,1.18),(-1.35,1.18),(-1.35,2.80-pocket_drop),(-3.0,4.45-pocket_drop)]))
        for a,bx in ((x-d-locate-.8,x-d-locate),(x+d+locate,x+d+locate+.8)):
            rails+=pair(along_x(a,bx,[(y0+.17,.50),(y0,.50),(-3.18,1.35),
                    (-3.18,7.83),(y0,8.68),(y0+.17,8.68)]))
    b=cut(b,pockets)
    b=join(b,rails)
    # Fixed landings at the USB and antenna edges. Only the PCB edge touches them.
    stops_xy=[]
    for x in (4.30,43.0):
        stops_xy.append(along_x(x-1.85,x+1.85,
            [(-.55,6.70),(-datum,6.70),(-datum,8.36),(-.44,rim),(-.55,rim)]))
    for y in (3.62,27.68):
        stops_xy.append(prism([(u,y-1.43,z) for u,z in
            [(-.55,6.70),(-datum,6.70),(-datum,8.36),(-.44,rim),(-.55,rim)]],(0,2.86,0)))
    b=join(b,stops_xy)
    relief=[]
    for side,c in stations:
        back=blade_inner+blade_t+rear_gap
        relief.append(edge_prism(side,c,blade_w+2*clear_width,
                   [(-.88,bottom),(back,bottom),(back,rim+1),(-.88,rim+1)]))
    b=cut(b,relief)
    return clean(join(b,[blade(side,c,bend) for side,c in stations]))
def make_top():
    s=end_chamfer(rect(x0,x1,y0,y1,joint,roof,2.45),roof,.43)
    cavity=rect(-gap,54+gap,-gap,30+gap,joint-1,ceiling,.74)
    s=s.cut(cavity)
    # Lower edge of the plate is printed first. Arms grow vertically off the face.
    # Relief behind each tab keeps neighboring toolpaths apart at the flexure.
    relief=[]
    for x in clip_x:
        relief+=pair(box(x-3.3,x+3.3,y0-.8,y0+.22,joint-.1,13.60))
    s=cut(s,relief)
    tabs=[]
    for x in clip_x:
        section=[(stem-tab_t+.36,1.75),(stem,1.75),(tooth_y,2.80),
            (tooth_y,3.0),(stem,3.80),(stem,13.83),(y0+.20,14.28),
            (y0+.52,14.28),(y0+.52,roof),(stem-tab_t+.45,roof),
            (stem-tab_t,roof-.45),(stem-tab_t,2.11)]
        tabs+=pair(along_x(x-tab_w/2,x+tab_w/2,section))
    s=join(s,tabs+[box(*p,seat+pcb_t+hold,ceiling+.22) for p in stops])
    # J1-8 & J14 share a stepped through-window, with no divider in the plug path.
    bank=along_z([(44.30,0.05),(54.55,0.05),(54.55,23.30),
                  (38.97,23.30),(38.97,8.52),(44.30,8.52)],joint-0.08,roof+1)
    bank=bank.makeFillet(.43,[e for e in bank.Edges if e.BoundBox.ZLength>1.50])
    windows=[bank,
        rect(20.27,40.24,-.35,4.02,ceiling-.06,roof+1,.55),
        rect(25.32,37.52,21.10,27.98,ceiling-.06,roof+1,.62),
        rect(-.35,9.10,1.20,5.78,ceiling-.06,roof+1,.55),
        box(8.30,23.70,y0-1,0.25,joint-1,ceiling),
        racetrack(11.9,16.1,25.2,ceiling-.1,roof+1,1.48)]
    for y in (15,20):
        windows += [cyl(11.5,y,ceiling-.25,2.5,1.72),
              Part.makeCone(1.72,2.15,.43,V(11.5,y,roof-.42))]
    # Tilted slots, rounded at each end.
    for x in (27.5,30.5,33.5,36.5):
        slot=racetrack(-3.15,3.15,0,ceiling-.2,roof+1,.77)
        slot.rotate(V(),V(0,0,1),68)
        slot.translate(V(x,13,0))
        windows.append(slot)
    s=cut(s,windows)
    # Recessed R1 identifier. Small flat bridges only, no floating islands.
    glyphs=[]
    def mark(x,y,p):
        glyphs.append(along_z([(x+u,y+v) for u,v in p],roof-.40,roof+.1))
    mark(16.1,12.6,[(0,0),(1.05,0),(1.05,2.05),(2.12,2.05),(3.47,0),(4.78,0),
      (3.28,2.20),(4.45,3.03),(4.45,5.02),(3.45,6.0),(0,6.0),(0,4.94),
      (3.05,4.94),(3.39,4.60),(3.39,3.50),(2.95,3.11),(0,3.11)])
    mark(21.45,12.6,[(0,3.8),(1.36,4.65),(1.36,0),(2.48,0),(2.48,6.0),
       (1.45,6.0),(0,5.10)])
    # S, +, - directly over the three columns of J1.
    mark(46.8-.86,24.1,[(0,0),(1.72,0),(1.72,1.55),(.53,1.55),(.53,2.03),
       (1.72,2.03),(1.72,2.56),(0,2.56),(0,1.02),(1.19,1.02),(1.19,.53),(0,.53)])
    mark(49.34,25.38,[(-.91,-.27),(-.27,-.27),(-.27,-.91),(.27,-.91),(.27,-.27),
       (.91,-.27),(.91,.27),(.27,.27),(.27,.91),(-.27,.91),(-.27,.27),(-.91,.27)])
    glyphs.append(box(51.02,52.74,25.11,25.65,roof-.40,roof+.1))
    return clean(cut(s,glyphs))
def write_mesh(s,filename):
    m=MeshPart.meshFromShape(Shape=s, LinearDeflection=.014,AngularDeflection=.11,Relative=False)
    print(filename, s.BoundBox, round(s.Volume,2), 'mm3', m.CountFacets, 'facets', m.isSolid())
    assert m.isSolid()
    m.write(str(out/filename))
if __name__=='__main__':
    b=make_base()
    t=make_top()
    b.exportStep(str(out/'MiniR1-Base-V2.step'))
    write_mesh(b,'MiniR1-Base-V2.stl')
    t.rotate(V(0,15,roof/2),V(1,0,0),180)
    t.translate(V(0,43,0))
    write_mesh(Part.makeCompound([b,t]),'MiniR1-Both-V2.stl')
