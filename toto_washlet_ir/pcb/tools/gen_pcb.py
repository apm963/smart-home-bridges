import pcbnew, sys, os, math, heapq
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sx import parse, find, first

W = sys.argv[1]
PROJECT = "toto_washlet_ir"
FPDIR = "/Applications/KiCad/KiCad.app/Contents/SharedSupport/footprints"
OX, OY = 100.0, 60.0          # board origin on the page
BW, BH = 72.0, 54.0
mm, MM = pcbnew.FromMM, pcbnew.ToMM
def V(x, y): return pcbnew.VECTOR2I(mm(OX + x), mm(OY + y))

# ---- netlist from the schematic ----
nl = parse(open(os.path.join(W, "net.net")).read())
comps = {}
for c in find(first(nl, "components"), "comp"):
    ref = str(first(c, "ref")[1])
    fields = {}
    for fl in find(first(c, "fields") or [], "field"):
        fields[str(first(fl, "name")[1])] = str(fl[2]) if len(fl) > 2 else ""
    comps[ref] = dict(value=str(first(c, "value")[1]), fp=str(first(c, "footprint")[1]),
                      uuid=str(first(c, "tstamps")[1]), fields=fields)
padnet = {}
for n in find(first(nl, "nets"), "net"):
    name = str(first(n, "name")[1])
    for node in find(n, "node"):
        padnet[(str(first(node, "ref")[1]), str(first(node, "pin")[1]))] = name

board = pcbnew.BOARD()
nets = {}
def net(name):
    if name not in nets:
        ni = pcbnew.NETINFO_ITEM(board, name); board.Add(ni); nets[name] = ni
    return nets[name]

PLACE = {   # ref: (x, y, rotation) of the footprint origin
    "U1": (38, 12.0, 0),
    "D2": (10, 13, 270), "R1": (10, 8.5, 0), "Q1": (16.5, 14.5, 0), "R2": (14.5, 19, 0),
    "U4": (4.5, 22, 270), "C3": (10, 28, 0), "R4": (27.66, 28.5, 180),
    "J2": (12, 48, 0), "R3": (10, 38, 0), "U2": (25, 34, 0), "U3": (25, 42, 0),
    "J1": (53, 48, 0), "C1": (60, 36, 180), "J3": (66, 30, 0),
    "D1": (62, 14, 270), "C2": (53.5, 10, 0),
    "H1": (4, 4, 0), "H2": (68, 4, 0), "H3": (4, 50, 0), "H4": (68, 50, 0),
}
REFPOS = {"J1": (47.3, 51.5, 0), "J2": (22.6, 51.5, 0), "J3": (66, 38.3, 0), "C1": (57.5, 29.6, 0),
          "Q1": (25.2, 14.5, 0), "R2": (19.6, 21.3, 0), "D2": (8.4, 10.3, 0), "U4": (6.9, 29.3, 0), "U2": (28.8, 31.9, 0), "U3": (28.8, 39.9, 0),
          "U1": (38, 25.1, 0), "R3": (15.1, 40.3, 0), "R1": (15.1, 6.3, 0)}
SOLID = {("J1", "1"), ("J1", "2"), ("J3", "1"), ("J3", "2"), ("C1", "1"), ("C1", "2"), ("Q1", "1")}
fps = {}
for ref, (x, y, r) in PLACE.items():
    lib, name = comps[ref]["fp"].split(":")
    d = os.path.join(W, lib + ".pretty") if lib == PROJECT else os.path.join(FPDIR, lib + ".pretty")
    fp = pcbnew.FootprintLoad(d, name)
    fp.SetFPID(pcbnew.LIB_ID(lib, name))
    fp.SetReference(ref); fp.SetValue(comps[ref]["value"])
    fp.SetPosition(V(x, y)); fp.SetOrientationDegrees(r)
    fp.SetPath(pcbnew.KIID_PATH("/" + comps[ref]["uuid"]))
    for fname in ("Datasheet", "Description"):
        fp.SetField(fname, comps[ref]["fields"].get(fname, ""))
        fld = fp.GetField(fname)
        if fld: fld.SetVisible(False)
    if ref in REFPOS:
        rx, ry, rang = REFPOS[ref]
        t = fp.Reference(); t.SetPosition(V(rx, ry)); t.SetTextAngle(pcbnew.EDA_ANGLE(rang, pcbnew.DEGREES_T))
        t.SetTextSize(pcbnew.VECTOR2I(mm(0.9), mm(0.9))); t.SetTextThickness(mm(0.14))
    board.Add(fp)
    for p in fp.Pads():
        key = (ref, p.GetNumber())
        if key in padnet:
            p.SetNet(net(padnet[key]))
        if key in SOLID:
            p.SetLocalZoneConnection(pcbnew.ZONE_CONNECTION_FULL)
    if ref.startswith("H"):
        fp.Reference().SetVisible(False)
    fps[ref] = fp

# ---- outline ----
def edge_rect(x1, y1, x2, y2, rad):
    def seg(a, b):
        s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_SEGMENT); s.SetStart(V(*a)); s.SetEnd(V(*b))
        s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1)); board.Add(s)
    def arc(c, start, ang):
        s = pcbnew.PCB_SHAPE(board); s.SetShape(pcbnew.SHAPE_T_ARC); s.SetCenter(V(*c)); s.SetStart(V(*start))
        s.SetArcAngleAndEnd(pcbnew.EDA_ANGLE(ang, pcbnew.DEGREES_T), True)
        s.SetLayer(pcbnew.Edge_Cuts); s.SetWidth(mm(0.1)); board.Add(s)
    seg((x1 + rad, y1), (x2 - rad, y1)); seg((x2, y1 + rad), (x2, y2 - rad))
    seg((x2 - rad, y2), (x1 + rad, y2)); seg((x1, y2 - rad), (x1, y1 + rad))
    arc((x2 - rad, y1 + rad), (x2 - rad, y1), 90); arc((x2 - rad, y2 - rad), (x2, y2 - rad), 90)
    arc((x1 + rad, y2 - rad), (x1 + rad, y2), 90); arc((x1 + rad, y1 + rad), (x1, y1 + rad), 90)
edge_rect(0, 0, BW, BH, 3.0)

def silk(s, x, y, size=1.0, layer=pcbnew.F_SilkS, just=None, angle=0):
    t = pcbnew.PCB_TEXT(board); t.SetText(s); t.SetPosition(V(x, y)); t.SetLayer(layer)
    t.SetTextSize(pcbnew.VECTOR2I(mm(size), mm(size))); t.SetTextThickness(mm(size * 0.15))
    if just == "left": t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_LEFT)
    if just == "right": t.SetHorizJustify(pcbnew.GR_TEXT_H_ALIGN_RIGHT)
    if angle: t.SetTextAngle(pcbnew.EDA_ANGLE(angle, pcbnew.DEGREES_T))
    if layer == pcbnew.B_SilkS: t.SetMirrored(True)
    board.Add(t)

# ---- pads as routing obstacles ----
pads = []     # dict(x, y, r, net, ref, num, npth)
for ref, fp in fps.items():
    for p in fp.Pads():
        pos = p.GetPosition()
        try: sz = p.GetSize(pcbnew.F_Cu)
        except TypeError: sz = p.GetSize()
        r = max(MM(sz.x), MM(sz.y)) / 2
        if p.GetShape(pcbnew.F_Cu) == pcbnew.PAD_SHAPE_RECT if hasattr(p, "GetShape") else False:
            r *= 1.42
        npth = p.GetAttribute() == pcbnew.PAD_ATTRIB_NPTH
        pads.append(dict(x=MM(pos.x) - OX, y=MM(pos.y) - OY, r=r, net=p.GetNetname(), ref=ref, num=p.GetNumber(), npth=npth))

if "--place-only" in sys.argv:
    for p in pads:
        if p["net"]:
            print(f'{p["ref"]}.{p["num"]:>2} ({p["x"]:6.2f},{p["y"]:6.2f}) {p["net"]}')

# ---- a small two-layer grid router ----
G = 0.635
NX, NY = int(BW / G) + 1, int(BH / G) + 1
CLR = 0.3
WIDTH = {"+5V": 1.5, "/+5V_MCU": 0.8, "+3V3": 0.5, "Net-(U4-Vs)": 0.5, "Net-(D2-A)": 0.6, "Net-(D2-K)": 0.6}
DEFAULT_W = 0.4
VIA_R, VIA_DRILL = 0.4, 0.4
LAYERS = [pcbnew.F_Cu, pcbnew.B_Cu]
SEATNETS = {"Net-(J2-Pin_1)", "Net-(J2-Pin_2)", "Net-(R3-Pad2)"}
SEATX, SEATY = 30.6, 30.5
# No copper under or past the end of the XIAO away from its USB socket, where
# its chip antenna is: ground there detunes it.
ANT = (26.0, 18.3, 50.0, 27.0)
segs = [[], []]      # per layer: (x1, y1, x2, y2, halfwidth, net)
vias = []            # (x, y, net)
KEEP = []            # (x1, y1, x2, y2, net_allowed_prefixes)

def dseg(px, py, x1, y1, x2, y2):
    dx, dy = x2 - x1, y2 - y1
    if dx == 0 and dy == 0:
        return math.hypot(px - x1, py - y1)
    t = max(0.0, min(1.0, ((px - x1) * dx + (py - y1) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - x1 - t * dx, py - y1 - t * dy)

def free_grid(netname, hw, layer):
    """Cells where a track of half-width hw on this net may run."""
    ok = [[True] * NY for _ in range(NX)]
    obs = []
    for p in pads:
        if p["net"] != netname or p["npth"]:
            obs.append((p["x"], p["y"], p["x"], p["y"], p["r"] + (0.3 if p["npth"] else 0)))
    for (x1, y1, x2, y2, shw, n) in segs[layer]:
        if n != netname:
            obs.append((x1, y1, x2, y2, shw))
    for (x, y, n) in vias:
        if n != netname:
            obs.append((x, y, x, y, VIA_R))
    seat_net = netname in SEATNETS
    edge = 0.7 + hw
    for i in range(NX):
        x = i * G
        for j in range(NY):
            y = j * G
            if x < edge or y < edge or x > BW - edge or y > BH - edge:
                ok[i][j] = False; continue
            if not seat_net and x < SEATX + hw and y > SEATY - hw:
                ok[i][j] = False; continue
            if ANT[0] - hw < x < ANT[2] + hw and ANT[1] - hw < y < ANT[3] + hw:
                ok[i][j] = False; continue
            for (x1, y1, x2, y2, r) in obs:
                need = r + CLR + hw
                if abs(x - min(x1, x2)) > need + abs(x2 - x1) + 0.01 and abs(x - max(x1, x2)) > need + abs(x2 - x1) + 0.01:
                    continue
                if dseg(x, y, x1, y1, x2, y2) < need:
                    ok[i][j] = False; break
    return ok

def cell(x, y): return (int(round(x / G)), int(round(y / G)))

def route_net(netname, order_hint=None, prefer=(1.0, 1.6), allow_via=True):
    w = WIDTH.get(netname, DEFAULT_W); hw = w / 2
    mine = [p for p in pads if p["net"] == netname]
    if len(mine) < 2:
        return True
    grids = [free_grid(netname, hw, 0), free_grid(netname, hw, 1)]
    viaok = None
    def via_free(i, j):
        nonlocal viaok
        if viaok is None:
            a, b = free_grid(netname, VIA_R, 0), free_grid(netname, VIA_R, 1)
            viaok = [[a[x][y] and b[x][y] for y in range(NY)] for x in range(NX)]
        return viaok[i][j]
    # tree: start at the first pad, repeatedly connect the nearest unconnected pad
    mine.sort(key=lambda p: (order_hint or []).index(p["ref"] + "." + p["num"]) if order_hint else 0)
    tree = set()
    def add_pad(p):
        c = cell(p["x"], p["y"])
        tree.add((c[0], c[1], 0)); tree.add((c[0], c[1], 1))
    add_pad(mine[0]); todo = mine[1:]
    ok_all = True
    while todo:
        # nearest remaining pad to the tree
        def dist(p):
            c = cell(p["x"], p["y"]); return min(abs(c[0] - t[0]) + abs(c[1] - t[1]) for t in tree)
        todo.sort(key=dist); tgt = todo.pop(0)
        tc = cell(tgt["x"], tgt["y"])
        goals = {(tc[0], tc[1], 0), (tc[0], tc[1], 1)}
        pq = []; best = {}; prev = {}
        for t in tree:
            best[t] = 0; heapq.heappush(pq, (abs(t[0] - tc[0]) + abs(t[1] - tc[1]), 0, t))
        found = None
        while pq:
            _, cost, cur = heapq.heappop(pq)
            if cost > best.get(cur, 1e9): continue
            if cur in goals: found = cur; break
            i, j, l = cur
            for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                ni, nj = i + di, j + dj
                if not (0 <= ni < NX and 0 <= nj < NY): continue
                nxt = (ni, nj, l)
                if not grids[l][ni][nj] and nxt not in goals and nxt not in tree: continue
                turn = 0.0
                if cur in prev:
                    pi, pj, pl = prev[cur]
                    if pl == l and (i - pi, j - pj) != (di, dj): turn = 0.5
                nc = cost + prefer[l] + turn
                if nc < best.get(nxt, 1e9):
                    best[nxt] = nc; prev[nxt] = cur
                    heapq.heappush(pq, (nc + abs(ni - tc[0]) + abs(nj - tc[1]), nc, nxt))
            if allow_via:
                nxt = (i, j, 1 - l)
                is_pad = any(cell(p["x"], p["y"]) == (i, j) for p in mine)
                if is_pad or (grids[1 - l][i][j] and grids[l][i][j] and via_free(i, j)):
                    nc = cost + (0 if is_pad else 12)
                    if nc < best.get(nxt, 1e9):
                        best[nxt] = nc; prev[nxt] = cur
                        heapq.heappush(pq, (nc + abs(i - tc[0]) + abs(j - tc[1]), nc, nxt))
        if not found:
            print("FAILED", netname, tgt["ref"], tgt["num"]); ok_all = False; continue
        path = [found]
        while path[-1] in prev and path[-1] not in tree:
            path.append(prev[path[-1]])
        path.reverse()
        # emit segments
        src_pad = next((p for p in mine if cell(p["x"], p["y"]) == (path[0][0], path[0][1])), None)
        pts = [(c[0] * G, c[1] * G, c[2]) for c in path]
        if src_pad: pts[0] = (src_pad["x"], src_pad["y"], pts[0][2])
        pts[-1] = (tgt["x"], tgt["y"], pts[-1][2])
        run = [pts[0]]
        def flush(run):
            # merge collinear points
            out = [run[0]]
            for k in range(1, len(run)):
                if k + 1 < len(run):
                    a, b, c = out[-1], run[k], run[k + 1]
                    if abs((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])) < 1e-9:
                        continue
                out.append(run[k])
            l = run[0][2]
            for a, b in zip(out, out[1:]):
                if (a[0], a[1]) == (b[0], b[1]): continue
                segs[l].append((a[0], a[1], b[0], b[1], hw, netname))
        for k in range(1, len(pts)):
            if pts[k][2] != run[-1][2]:
                flush(run)
                x, y = pts[k][0], pts[k][1]
                if not any(cell(p["x"], p["y"]) == cell(x, y) for p in mine):
                    vias.append((x, y, netname))
                run = [pts[k]]
            else:
                run.append(pts[k])
        flush(run)
        for c in path: tree.add(c)
        add_pad(tgt)
    return ok_all

if "--place-only" not in sys.argv:
    ORDER = ["+5V", "/+5V_MCU", "Net-(D2-A)", "Net-(D2-K)", "Net-(J2-Pin_1)", "Net-(R3-Pad2)", "Net-(J2-Pin_2)",
             "/SEAT_FULL", "/SEAT_HALF", "/IR_TX", "/IR_RX", "Net-(U4-Vs)", "+3V3", "/SERVO"]
    allnets = sorted({p["net"] for p in pads if p["net"] and not p["net"].startswith("unconnected") and p["net"] != "GND"})
    assert set(ORDER) == set(allnets), (set(allnets) ^ set(ORDER))
    for n in ORDER:
        route_net(n)
    for l in (0, 1):
        for (x1, y1, x2, y2, hw, n) in segs[l]:
            t = pcbnew.PCB_TRACK(board); t.SetStart(V(x1, y1)); t.SetEnd(V(x2, y2)); t.SetWidth(mm(hw * 2))
            t.SetLayer(LAYERS[l]); t.SetNet(net(n)); board.Add(t)
    for (x, y, n) in vias:
        v = pcbnew.PCB_VIA(board); v.SetPosition(V(x, y)); v.SetNet(net(n))
        v.SetLayerPair(pcbnew.F_Cu, pcbnew.B_Cu); v.SetDrill(mm(VIA_DRILL))
        try: v.SetWidth(pcbnew.F_Cu, mm(VIA_R * 2))
        except TypeError: v.SetWidth(mm(VIA_R * 2))
        board.Add(v)
    print("segments:", len(segs[0]), "front,", len(segs[1]), "back; vias:", len(vias))

# ---- ground pours, kept off the seat-port side and the antenna ----
SEAT = (6.0, 31.0, 28.8, 53.3)
def zone(layer, netname=None, rect=(0, 0, BW, BH), keepout=None):
    z = pcbnew.ZONE(board); z.SetLayer(layer)
    o = z.Outline(); o.NewOutline()
    x1, y1, x2, y2 = rect
    for (x, y) in ((x1, y1), (x2, y1), (x2, y2), (x1, y2)):
        o.Append(mm(OX + x), mm(OY + y))
    if keepout:
        z.SetIsRuleArea(True); z.SetLayerSet(pcbnew.LSET.AllCuMask())
        clear = keepout == "antenna"      # no tracks or vias there either
        z.SetDoNotAllowZoneFills(True); z.SetDoNotAllowTracks(clear); z.SetDoNotAllowVias(clear)
        z.SetDoNotAllowPads(False); z.SetDoNotAllowFootprints(False)
        z.SetZoneName(keepout)
    else:
        z.SetNet(net(netname)); z.SetLocalClearance(mm(0.4)); z.SetMinThickness(mm(0.3))
        z.SetPadConnection(pcbnew.ZONE_CONNECTION_THERMAL)
        z.SetThermalReliefGap(mm(0.4)); z.SetThermalReliefSpokeWidth(mm(0.6))
        z.SetIslandRemovalMode(pcbnew.ISLAND_REMOVAL_MODE_ALWAYS)
    board.Add(z); return z
zone(pcbnew.F_Cu, keepout="seat port isolation", rect=SEAT)
zone(pcbnew.F_Cu, keepout="antenna", rect=ANT)
zone(pcbnew.F_Cu, "GND"); zone(pcbnew.B_Cu, "GND")

# ---- silkscreen ----
silk("Toto Washlet", 44.3, 33.6, 1.2)
silk("IR + flush", 44.3, 35.8, 1.2)
silk("smart-home-bridges", 42.4, 44.6, 0.8)
silk("rev 2", 42.4, 46.2, 0.8)
silk("5V IN", 43.5, 51.5, 1.0)
silk("GND", 49.5, 48, 0.8, just="right"); silk("+5V", 61.6, 48, 0.8, just="left")
silk("SEAT PORT", 15, 32.3, 1.0); silk("1+ FULL   1- HALF", 15, 34.2, 0.8)
silk("1", 8.6, 48, 0.8, just="right"); silk("2", 20.6, 48, 0.8, just="left")
silk("SERVO", 66.5, 27.2, 1.0)
silk("GND", 68.2, 30, 0.8, just="left"); silk("+5V", 68.2, 32.54, 0.8, just="left"); silk("SIG", 68.2, 35.08, 0.8, just="left")
silk("FULL", 34.4, 32.3, 0.8, just="left"); silk("HALF", 34.4, 40.3, 0.8, just="left")
silk("IR LED", 1.2, 10.3, 0.8, just="left"); silk("IR RX", 1.2, 29.3, 0.8, just="left")

bds = board.GetDesignSettings()
bds.SetCopperLayerCount(2)
board.SetFileName(os.path.join(W, PROJECT + ".kicad_pcb"))
pcbnew.ZONE_FILLER(board).Fill(board.Zones())
pcbnew.SaveBoard(os.path.join(W, PROJECT + ".kicad_pcb"), board)
print("saved")
