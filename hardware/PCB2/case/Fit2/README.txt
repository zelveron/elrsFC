Mini R1 / PCB2                 Snap-fit base V2
================================================

Already printed the first case?
Print only MiniR1-Base-V2.stl. Your existing lid still fits.
MiniR1-Both-V2.stl is for a fresh print of both parts.

Printing
Load at 100% in millimeters, flat floor on the bed. Leave supports off.
The base was sliced for a P2S with a 0.4 mm nozzle, 0.20 mm first layer,
0.16 mm layers, two walls and 15% infill. Estimated PLA use is 7.2 g.
Inspect the four spring tabs after printing. The gaps behind and beside
the tabs must be clear. Do not glue the springs to the case walls.

Assembly
1. Disconnect power and remove the servo plugs. Release the original lid.
2. Face the USB opening toward you. The spring tabs are along the rear
   and right walls. Route the antenna lead through the left slot.
3. Set the board against the fixed front and left guides, then press
   gently on its bare edges until it rests flat on the supports.
4. Align the original lid over the pins and engage all four clips. A thin
   seam is intentional. The lid should seat on the board's bare edges.
5. Confirm the PCB does not rattle or bow and the USB and servo plugs
   seat fully. If the lid resists, stop and check for trapped wire,
   printing debris, tight tabs or a solder tail touching a support.

Changes
Four flexible tabs push the PCB toward fixed guides on two adjacent
edges. The supports are 0.20 mm taller and the clip ramps sit 0.38 mm
lower. The lid and connector openings are unchanged.
Designed around the 54 x 30 x 1.6 mm Mini R1, with a nominal 0.26 mm
deflection at each side tab when fitted. CAD checks included board
outlines from 53.9 x 29.9 through 54.1 x 30.1 mm. Assess the physical
print before use. Fit and retention have not been tested on hardware.

MiniR1-Base-V2.step is the editable base with relaxed tabs.
mini_r1_fit2.py regenerates the models with FreeCAD 1.0's Python.
