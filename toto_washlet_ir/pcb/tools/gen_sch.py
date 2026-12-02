import sys, uuid, math, os
sys.path.insert(0, os.path.dirname(__file__))
from sx import parse, dump, find, first, Q
import symlib

OUT = sys.argv[1]
PROJECT = "toto_washlet_ir"
NS = uuid.UUID("6b3745e3-dd20-479f-b8c9-260c83b607db")
_n = [0]
def uid():
    _n[0] += 1
    return Q(str(uuid.uuid5(NS, f"sch-{_n[0]}")))
ROOT = uid()

def f(v):
    return ("%.4f" % v).rstrip("0").rstrip(".") if isinstance(v, float) else str(v)

# ---- the XIAO symbol, kept in a project library ----
def xiao_symbol():
    left = ["D0", "D1", "D2", "D3", "D4", "D5", "D6"]            # pins 1..7
    right = [("5V", 14, "power_in"), ("GND", 13, "power_in"), ("3V3", 12, "power_out"),
             ("D10", 11, "bidirectional"), ("D9", 10, "bidirectional"),
             ("D8", 9, "bidirectional"), ("D7", 8, "bidirectional")]
    def prop(name, val, x, y, hide=False):
        e = ["effects", ["font", ["size", "1.27", "1.27"]]]
        node = ["property", Q(name), Q(val), ["at", f(x), f(y), "0"]]
        if hide:
            node.append(["hide", "yes"])
        return node + [e]
    def pin(typ, x, y, a, name, num):
        return ["pin", typ, "line", ["at", f(x), f(y), str(a)], ["length", "2.54"],
                ["name", Q(name), ["effects", ["font", ["size", "1.27", "1.27"]]]],
                ["number", Q(str(num)), ["effects", ["font", ["size", "1.27", "1.27"]]]]]
    body = ["symbol", Q("XIAO_Socket_0_1"),
            ["rectangle", ["start", "-12.7", "10.16"], ["end", "12.7", "-10.16"],
             ["stroke", ["width", "0.254"], ["type", "default"]], ["fill", ["type", "background"]]]]
    pins = ["symbol", Q("XIAO_Socket_1_1")]
    for i, name in enumerate(left):
        pins.append(pin("bidirectional", -15.24, 7.62 - 2.54 * i, 0, name, i + 1))
    for i, (name, num, typ) in enumerate(right):
        pins.append(pin(typ, 15.24, 7.62 - 2.54 * i, 180, name, num))
    return ["symbol", Q("XIAO_Socket"),
            ["pin_names", ["offset", "1.016"]],
            ["exclude_from_sim", "no"], ["in_bom", "yes"], ["on_board", "yes"],
            prop("Reference", "U", -12.7, 11.43),
            prop("Value", "XIAO_Socket", 0, -11.43),
            prop("Footprint", "toto_washlet_ir:XIAO_Socket_2x07_P2.54mm", 0, 0, True),
            prop("Datasheet", "https://wiki.seeedstudio.com/XIAO_ESP32C3_Getting_Started/", 0, 0, True),
            prop("Description", "Seeed Studio XIAO (ESP32-C3, C6 or S3) on two 1x7 sockets, USB end at pins 1 and 14", 0, 0, True),
            body, pins]

libsyms = {}
def getsym(libname, name):
    key = f"{libname}:{name}"
    if key not in libsyms:
        if libname == PROJECT:
            s = xiao_symbol(); s[1] = Q(key)
        else:
            s = symlib.load(libname, name)
        libsyms[key] = s
    return libsyms[key]

items = []
parts = {}
pwr_n = [0]

def rot(x, y, r):
    r %= 360
    return {0: (x, y), 90: (-y, x), 180: (-x, -y), 270: (y, -x)}[r]

def place(ref, libname, name, x, y, r=0, value=None, footprint="", ref_at=None, val_at=None, hide_ref=False, hide_val=False, text_angle="0"):
    s = getsym(libname, name)
    props = {p[1]: p for p in find(s, "property")}
    def pos(pname, override):
        if override:
            return x + override[0], y + override[1]
        at = first(props[pname], "at")
        dx, dy = rot(float(at[1]), float(at[2]), r)
        return x + dx, y - dy
    def P(pname, val, xy, hide=False, just=None):
        e = ["effects", ["font", ["size", "1.27", "1.27"]]]
        if just:
            e.append(["justify"] + just)
        node = ["property", Q(pname), Q(val), ["at", f(xy[0]), f(xy[1]), text_angle if pname in ("Reference", "Value") else "0"]]
        if hide:
            node.append(["hide", "yes"])
        return node + [e]
    val = value if value is not None else str(props["Value"][2])
    node = ["symbol", ["lib_id", Q(f"{libname}:{name}")], ["at", f(x), f(y), str(r)], ["unit", "1"],
            ["exclude_from_sim", "no"], ["in_bom", "no" if ref[0] in "H#" else "yes"], ["on_board", "yes"], ["dnp", "no"],
            ["uuid", uid()],
            P("Reference", ref, pos("Reference", ref_at), hide_ref, ["left"] if ref_at and ref_at[0] > 0 else None),
            P("Value", val, pos("Value", val_at), hide_val, ["left"] if val_at and val_at[0] > 0 else None),
            P("Footprint", footprint, (x, y), True),
            P("Datasheet", str(props["Datasheet"][2]) if "Datasheet" in props else "", (x, y), True),
            P("Description", str(props["Description"][2]) if "Description" in props else "", (x, y), True)]
    pp = symlib.pins(s)
    for num in pp:
        node.append(["pin", Q(num), ["uuid", uid()]])
    node.append(["instances", ["project", Q(PROJECT), ["path", Q("/" + ROOT), ["reference", Q(ref)], ["unit", "1"]]]])
    items.append(node)
    parts[ref] = dict(x=x, y=y, r=r, pins=pp)
    return node

def pin(ref, num):
    """Schematic position of a pin's connection point and its outward direction."""
    p = parts[ref]; q = p["pins"][str(num)]
    dx, dy = rot(q["x"], q["y"], p["r"])
    a = (q["a"] + p["r"]) % 360
    out = {0: (-1, 0), 180: (1, 0), 90: (0, 1), 270: (0, -1)}[a]   # schematic y is down
    return (round(p["x"] + dx, 4), round(p["y"] - dy, 4)), out

def wire(*pts):
    for a, b in zip(pts, pts[1:]):
        items.append(["wire", ["pts", ["xy", f(a[0]), f(a[1])], ["xy", f(b[0]), f(b[1])]],
                      ["stroke", ["width", "0"], ["type", "default"]], ["uuid", uid()]])

def junction(pt):
    items.append(["junction", ["at", f(pt[0]), f(pt[1])], ["diameter", "0"], ["color", "0", "0", "0", "0"], ["uuid", uid()]])

def label(name, pt, direction):
    ang, just = {(1, 0): (0, ["left", "bottom"]), (-1, 0): (180, ["right", "bottom"]),
                 (0, -1): (90, ["left", "bottom"]), (0, 1): (270, ["right", "bottom"])}[direction]
    items.append(["label", Q(name), ["at", f(pt[0]), f(pt[1]), str(ang)],
                  ["effects", ["font", ["size", "1.27", "1.27"]], ["justify"] + just], ["uuid", uid()]])

def noconn(ref, num):
    pt, _ = pin(ref, num)
    items.append(["no_connect", ["at", f(pt[0]), f(pt[1])], ["uuid", uid()]])

def power(kind, pt, direction=None):
    """Power symbol at pt. direction is the way the symbol points (default: natural)."""
    pwr_n[0] += 1
    natural = (0, 1) if kind == "GND" else (0, -1)
    direction = direction or natural
    if kind == "GND":
        r = {(0, 1): 0, (1, 0): 90, (0, -1): 180, (-1, 0): 270}[direction]
    else:
        r = {(0, -1): 0, (-1, 0): 90, (0, 1): 180, (1, 0): 270}[direction]
    off = 3.81 if direction[1] else 5.08
    place(f"#PWR{pwr_n[0]:02d}", "power", kind, pt[0], pt[1], r,
          val_at=(direction[0] * off, direction[1] * off), ref_at=(0, 0), hide_ref=True)

def stub(ref, num, length=2.54):
    pt, out = pin(ref, num)
    end = (round(pt[0] + out[0] * length, 4), round(pt[1] + out[1] * length, 4))
    wire(pt, end)
    return end, out

def net(ref, num, name, length=5.08):
    end, out = stub(ref, num, length)
    label(name, end, out)

def pwr(ref, num, kind, length=2.54):
    end, out = stub(ref, num, length)
    power(kind, end, out)

def text(s, x, y, size=1.27, bold=False):
    font = ["font", ["size", f(size), f(size)]]
    if bold:
        font.append(["bold", "yes"])
    items.append(["text", Q(s), ["exclude_from_sim", "no"], ["at", f(x), f(y), "0"],
                  ["effects", font, ["justify", "left", "bottom"]], ["uuid", uid()]])

R_FP = "Resistor_THT:R_Axial_DIN0207_L6.3mm_D2.5mm_P10.16mm_Horizontal"
TB_FP = "TerminalBlock_Phoenix:TerminalBlock_Phoenix_MKDS-1,5-2-5.08_1x02_P5.08mm_Horizontal"

# ---------------- Power ----------------
text("POWER  5 V in, 3 A", 20.32, 25.4, 2.0, True)
place("J1", "Connector", "Screw_Terminal_01x02", 33.02, 43.18, 180, value="5V IN", footprint=TB_FP,
      ref_at=(-2.54, -8.89), val_at=(-2.54, -6.35))
(p1, _), (p2, _) = pin("J1", 1), pin("J1", 2)
wire(p1, (45.72, p1[1]), (45.72, 50.8)); power("GND", (45.72, 50.8))
wire(p2, (53.34, p2[1]))
power("+5V", (53.34, 35.56)); wire((53.34, 35.56), (53.34, p2[1]))
text("J1 pin 2 = +5V, pin 1 = GND.\nWires can be soldered straight\ninto the holes instead.", 20.32, 66.04)

place("C1", "Device", "C_Polarized", 68.58, 43.18, value="1000uF 16V", footprint="Capacitor_THT:CP_Radial_D10.0mm_P5.00mm",
      ref_at=(2.54, -1.27), val_at=(2.54, 1.27))
pwr("C1", 1, "+5V"); pwr("C1", 2, "GND")
text("at the servo header", 60.96, 58.42)

place("D1", "Diode", "1N5817", 96.52, 38.1, 0, footprint="Diode_THT:D_DO-41_SOD81_P10.16mm_Horizontal")
(dk, _), (da, _) = pin("D1", 1), pin("D1", 2)
wire(da, (105.41, da[1])); power("+5V", (105.41, 35.56)); wire((105.41, 35.56), (105.41, da[1]))
wire(dk, (83.82, dk[1])); label("+5V_MCU", (83.82, dk[1]), (-1, 0))
place("C2", "Device", "C_Polarized", 88.9, 45.72, value="470uF 16V", footprint="Capacitor_THT:CP_Radial_D8.0mm_P3.50mm",
      ref_at=(2.54, -1.27), val_at=(2.54, 1.27))
(c2p, _), _ = pin("C2", 1), None
wire(c2p, (88.9, dk[1])); junction((88.9, dk[1]))
pwr("C2", 2, "GND")
place("#FLG01", "power", "PWR_FLAG", 88.9, 38.1, 0, hide_ref=True, ref_at=(0, 0), val_at=(0, -5.08))
text("D1 lets USB and the supply be\nconnected together, and with C2\nrides the XIAO through servo dips.", 81.28, 66.04)

power("+5V", (25.4, 81.28)); wire((25.4, 81.28), (38.1, 81.28))
place("#FLG02", "power", "PWR_FLAG", 38.1, 81.28, 0, hide_ref=True, ref_at=(0, 0), val_at=(0, -5.08))
power("GND", (53.34, 81.28)); wire((53.34, 81.28), (66.04, 81.28))
place("#FLG03", "power", "PWR_FLAG", 66.04, 81.28, 0, hide_ref=True, ref_at=(0, 0), val_at=(0, -5.08))

# ---------------- MCU ----------------
text("MICROCONTROLLER", 111.76, 81.28, 2.0, True)
text("Seeed Studio XIAO ESP32-C3. The C6 and S3 fit too.", 111.76, 85.09)
place("U1", PROJECT, "XIAO_Socket", 147.32, 101.6, value="XIAO ESP32-C3",
      footprint="toto_washlet_ir:XIAO_Socket_2x07_P2.54mm")
for num, name in [(2, "IR_TX"), (3, "IR_RX"), (4, "SERVO"), (5, "SEAT_FULL"), (6, "SEAT_HALF")]:
    net("U1", num, name)
for num in (1, 7, 8, 9, 10, 11):
    noconn("U1", num)
net("U1", 14, "+5V_MCU")
pwr("U1", 13, "GND", 17.78)
pwr("U1", 12, "+3V3", 7.62)
text("Pin    C3       C6       S3\n"
     "D1   GPIO3   GPIO1   GPIO2    IR LED drive\n"
     "D2   GPIO4   GPIO2   GPIO3    IR receiver\n"
     "D3   GPIO5   GPIO21  GPIO4    servo signal\n"
     "D4   GPIO6   GPIO22  GPIO5    seat full flush\n"
     "D5   GPIO7   GPIO23  GPIO6    seat half flush\n"
     "D0, D8, D9 set the boot mode on the C3: left free.", 116.84, 137.16)

# ---------------- IR transmit ----------------
text("IR TRANSMIT", 177.8, 25.4, 2.0, True)
place("R1", "Device", "R", 213.36, 38.1, value="33", footprint=R_FP, ref_at=(2.54, -1.27), val_at=(2.54, 1.27))
place("D2", "Device", "LED", 213.36, 49.53, 90, value="TSAL6200", footprint="LED_THT:LED_D5.0mm_Horizontal_O1.27mm_Z3.0mm",
      ref_at=(5.08, -1.27), val_at=(11.43, 1.27), text_angle="90")
place("Q1", "Transistor_FET", "2N7000", 210.82, 60.96, footprint="Package_TO_SOT_THT:TO-92_Inline_Wide",
      ref_at=(6.35, -1.27), val_at=(6.35, 1.27))
r1a, r1b = pin("R1", 1)[0], pin("R1", 2)[0]
la, lk = pin("D2", 2)[0], pin("D2", 1)[0]
qd, qs, qg = pin("Q1", 3)[0], pin("Q1", 1)[0], pin("Q1", 2)[0]
wire((213.36, 30.48), r1a); label("+5V_MCU", (213.36, 30.48), (0, -1))
wire(r1b, la); wire(lk, qd)
wire(qs, (qs[0], 68.58)); power("GND", (qs[0], 68.58))
wire(qg, (198.12, qg[1]), (190.5, qg[1])); label("IR_TX", (190.5, qg[1]), (-1, 0))
junction((198.12, qg[1]))
place("R2", "Device", "R", 198.12, 67.31, value="10k", footprint=R_FP, ref_at=(2.54, -1.27), val_at=(2.54, 1.27))
wire((198.12, qg[1]), pin("R2", 1)[0])
pwr("R2", 2, "GND")

# ---------------- IR receive ----------------
text("IR RECEIVE  (for learning codes)", 187.96, 82.55, 2.0, True)
place("U4", "Interface_Optical", "TSOP382xx", 200.66, 104.14, value="TSOP38238",
      footprint="OptoDevice:Vishay_MINICAST-3Pin", ref_at=(-10.16, -8.89), val_at=(-10.16, 8.89))
uo, ug, uv = pin("U4", 1)[0], pin("U4", 2)[0], pin("U4", 3)[0]
wire(uv, (218.44, uv[1]), (226.06, uv[1]))
place("R4", "Device", "R", 218.44, 95.25, value="100", footprint=R_FP, ref_at=(-3.81, -1.27), val_at=(-3.81, 1.27))
wire((218.44, uv[1]), pin("R4", 2)[0]); power("+3V3", pin("R4", 1)[0]); junction((218.44, uv[1]))
place("C3", "Device", "C", 226.06, 104.14, value="10uF", footprint="Capacitor_THT:C_Disc_D5.0mm_W2.5mm_P5.00mm",
      ref_at=(2.54, -1.27), val_at=(2.54, 1.27))
wire((226.06, uv[1]), pin("C3", 1)[0])
place("#FLG04", "power", "PWR_FLAG", 226.06, uv[1], 0, hide_ref=True, ref_at=(0, 0), val_at=(0, -5.08))
wire(ug, (218.44, ug[1]), (226.06, ug[1]), pin("C3", 2)[0])
wire((218.44, ug[1]), (218.44, 113.03)); power("GND", (218.44, 113.03)); junction((218.44, ug[1]))
wire(uo, (213.36, uo[1])); label("IR_RX", (213.36, uo[1]), (1, 0))

# ---------------- Servo ----------------
text("SERVO  DS3225", 20.32, 93.98, 2.0, True)
place("J3", "Connector_Generic", "Conn_01x03", 30.48, 106.68, 180, value="SERVO",
      footprint="Connector_PinHeader_2.54mm:PinHeader_1x03_P2.54mm_Vertical", ref_at=(-2.54, -7.62), val_at=(-2.54, 7.62))
s1, s2, s3 = pin("J3", 1)[0], pin("J3", 2)[0], pin("J3", 3)[0]
wire(s3, (40.64, s3[1])); label("SERVO", (40.64, s3[1]), (1, 0))
wire(s2, (53.34, s2[1]), (53.34, 99.06)); power("+5V", (53.34, 99.06))
wire(s1, (45.72, s1[1]), (45.72, 114.3)); power("GND", (45.72, 114.3))
text("Pin 1 GND (black or brown)\nPin 2 +5V (red)\nPin 3 signal (white or orange)", 20.32, 127.0)

# ---------------- Seat flush port ----------------
text("SEAT FLUSH PORT  25 V for 1 s, polarity = flush type", 20.32, 142.24, 2.0, True)
place("J2", "Connector", "Screw_Terminal_01x02", 30.48, 165.1, 180, value="SEAT PORT", footprint=TB_FP,
      ref_at=(-2.54, -8.89), val_at=(-2.54, -6.35))
place("R3", "Device", "R", 48.26, 165.1, 90, value="10k", footprint=R_FP, ref_at=(0, -3.81), val_at=(0, 3.81))
place("U2", "Isolator", "PC817", 83.82, 154.94, footprint="Package_DIP:DIP-4_W7.62mm")
place("U3", "Isolator", "PC817", 83.82, 177.8, footprint="Package_DIP:DIP-4_W7.62mm")
j1, j2 = pin("J2", 1)[0], pin("J2", 2)[0]
ra, rb = pin("R3", 1)[0], pin("R3", 2)[0]
u2a, u2k, u2e, u2c = [pin("U2", n)[0] for n in (1, 2, 3, 4)]
u3a, u3k, u3e, u3c = [pin("U3", n)[0] for n in (1, 2, 3, 4)]
wire(j1, ra)
# after the resistor: U2 anode and U3 cathode
wire(rb, (60.96, rb[1])); junction((60.96, rb[1]))
wire((60.96, rb[1]), (60.96, u2a[1]), u2a)
wire((60.96, rb[1]), (60.96, u3k[1]), u3k)
# the other port pin: U2 cathode and U3 anode
wire(j2, (38.1, j2[1]), (38.1, 170.18), (68.58, 170.18)); junction((68.58, 170.18))
wire((68.58, 170.18), (68.58, u2k[1]), u2k)
wire((68.58, 170.18), (68.58, u3a[1]), u3a)
wire(u2c, (96.52, u2c[1])); label("SEAT_FULL", (96.52, u2c[1]), (1, 0))
wire(u3c, (96.52, u3c[1])); label("SEAT_HALF", (96.52, u3c[1]), (1, 0))
wire(u2e, (93.98, u2e[1]), (93.98, 162.56)); power("GND", (93.98, 162.56))
wire(u3e, (93.98, u3e[1]), (93.98, 185.42)); power("GND", (93.98, 185.42))
text("J2 pin 1 positive = full flush (U2 conducts).\nJ2 pin 1 negative = half flush (U3 conducts).\nIf they come out swapped, swap the two wires.\nNo connection between this side and GND.", 110.49, 165.1)

# ---------------- Mounting holes ----------------
for i in range(4):
    place(f"H{i+1}", "Mechanical", "MountingHole", 248.92 + 10.16 * (i % 2), 144.78 + 10.16 * (i // 2),
          value="M3", footprint="MountingHole:MountingHole_3.2mm_M3", ref_at=(0, -5.08), val_at=(0, 5.08), hide_val=True)

doc = ["kicad_sch", ["version", "20260306"], ["generator", Q("eeschema")], ["generator_version", Q("10.0")],
       ["uuid", ROOT], ["paper", Q("A4")],
       ["title_block", ["title", Q("Toto Washlet IR remote and flush controller")], ["date", Q("2026-11-30")],
        ["rev", Q("1")], ["comment", "1", Q("smart-home-bridges / toto_washlet_ir")]],
       ["lib_symbols"] + list(libsyms.values())] + items + [
       ["sheet_instances", ["path", Q("/"), ["page", Q("1")]]], ["embedded_fonts", "no"]]
os.makedirs(OUT, exist_ok=True)
open(os.path.join(OUT, PROJECT + ".kicad_sch"), "w").write(dump(doc) + "\n")
lib = ["kicad_symbol_lib", ["version", "20251024"], ["generator", Q("kicad_symbol_editor")], ["generator_version", Q("10.0")], xiao_symbol()]
open(os.path.join(OUT, PROJECT + ".kicad_sym"), "w").write(dump(lib) + "\n")
import json
pro = {"meta": {"filename": PROJECT + ".kicad_pro", "version": 3},
       "board": {"design_settings": {"rules": {"min_clearance": 0.2, "min_track_width": 0.2, "min_via_diameter": 0.6,
                                               "min_through_hole_diameter": 0.3, "min_copper_edge_clearance": 0.5,
                                               "min_hole_clearance": 0.25, "min_hole_to_hole": 0.25}}},
       "net_settings": {"classes": [{"name": "Default", "clearance": 0.2, "track_width": 0.4,
                                     "via_diameter": 0.8, "via_drill": 0.4}]}}
open(os.path.join(OUT, PROJECT + ".kicad_pro"), "w").write(json.dumps(pro, indent=2) + "\n")
open(os.path.join(OUT, "sym-lib-table"), "w").write(
    '(sym_lib_table\n  (version 7)\n  (lib (name "toto_washlet_ir")(type "KiCad")(uri "${KIPRJMOD}/toto_washlet_ir.kicad_sym")(options "")(descr "Project symbols"))\n)\n')
print("wrote", OUT, "parts:", sorted(k for k in parts if not k.startswith("#")))
