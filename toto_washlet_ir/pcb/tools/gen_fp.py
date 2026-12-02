"""Writes the project footprint library: a socketed XIAO, USB end at the top."""
import sys, os
out = os.path.join(sys.argv[1], "toto_washlet_ir.pretty")
os.makedirs(out, exist_ok=True)
left = ["D0", "D1", "D2", "D3", "D4", "D5", "D6"]
right = ["D7", "D8", "D9", "D10", "3V3", "GND", "5V"]      # pins 8..14, bottom to top
L = []
A = L.append
A('(footprint "XIAO_Socket_2x07_P2.54mm"')
A('\t(version 20241229)\n\t(generator "pcbnew")\n\t(generator_version "9.0")\n\t(layer "F.Cu")')
A('\t(descr "Seeed Studio XIAO (ESP32-C3, C6, S3) on two 1x7 2.54mm sockets, rows 15.24mm apart, USB end at pins 1 and 14")')
A('\t(tags "XIAO ESP32 socket")')
def prop(name, val, x, y, layer, hide=False):
    h = "\n\t\t(hide yes)" if hide else ""
    A(f'\t(property "{name}" "{val}"\n\t\t(at {x} {y} 0)\n\t\t(layer "{layer}"){h}\n\t\t(effects (font (size 1 1) (thickness 0.15)))\n\t)')
prop("Reference", "REF**", 0, 13.2, "F.SilkS")
prop("Value", "XIAO_Socket_2x07_P2.54mm", 0, 14.8, "F.Fab")
def line(x1, y1, x2, y2, layer, w=0.12):
    A(f'\t(fp_line (start {x1} {y1}) (end {x2} {y2}) (stroke (width {w}) (type solid)) (layer "{layer}"))')
def rect(x1, y1, x2, y2, layer, w=0.12):
    A(f'\t(fp_rect (start {x1} {y1}) (end {x2} {y2}) (stroke (width {w}) (type solid)) (fill no) (layer "{layer}"))')
def text(s, x, y, layer="F.SilkS", size=0.8, just=None):
    j = f" (justify {just})" if just else ""
    A(f'\t(fp_text user "{s}" (at {x} {y} 0) (layer "{layer}") (effects (font (size {size} {size}) (thickness 0.12)){j}))')
# module outline 17.8 x 21, USB connector at the top
rect(-8.9, -10.5, 8.9, 10.5, "F.Fab", 0.1)
rect(-9.05, -10.65, 9.05, 10.65, "F.SilkS")
rect(-4.5, -11.3, 4.5, -10.65, "F.SilkS")
rect(-9.4, -12.0, 9.4, 11.0, "F.CrtYd", 0.05)
text("USB", 0, -9.4)
for i, name in enumerate(left):
    y = -7.62 + 2.54 * i
    shape = "rect" if i == 0 else "circle"
    A(f'\t(pad "{i+1}" thru_hole {shape} (at -7.62 {y:.2f}) (size 1.7 1.7) (drill 1) (layers "*.Cu" "*.Mask"))')
    text(name, -6.2, round(y, 2), just="left")
for i, name in enumerate(right):
    y = 7.62 - 2.54 * i
    A(f'\t(pad "{i+8}" thru_hole circle (at 7.62 {y:.2f}) (size 1.7 1.7) (drill 1) (layers "*.Cu" "*.Mask"))')
    text(name, 6.2, round(y, 2), just="right")
A('\t(embedded_fonts no)\n)')
open(os.path.join(out, "XIAO_Socket_2x07_P2.54mm.kicad_mod"), "w").write("\n".join(L) + "\n")
open(os.path.join(sys.argv[1], "fp-lib-table"), "w").write(
    '(fp_lib_table\n  (version 7)\n  (lib (name "toto_washlet_ir")(type "KiCad")(uri "${KIPRJMOD}/toto_washlet_ir.pretty")(options "")(descr "Project footprints"))\n)\n')
