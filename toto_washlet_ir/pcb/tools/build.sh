#!/bin/sh
# usage: build.sh <workdir>
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
W=$1
P=/Applications/KiCad/KiCad.app/Contents/Frameworks/Python.framework/Versions/Current/bin/python3
K=/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli
rm -rf "$W"; mkdir -p "$W"
python3 -I "$HERE/gen_sch.py" "$W" >/dev/null
python3 -I "$HERE/gen_fp.py" "$W"
cd "$W"
$K sch export netlist --format kicadsexpr -o net.net toto_washlet_ir.kicad_sch >/dev/null 2>&1
$P "$HERE/gen_pcb.py" "$W" 2>&1 | grep -v "Fontconfig\|stdpbase" || true
$K sch erc --severity-all --format report -o erc.rpt toto_washlet_ir.kicad_sch >/dev/null 2>&1 || true
$K pcb drc --severity-all --schematic-parity --format report -o drc.rpt toto_washlet_ir.kicad_pcb >/dev/null 2>&1 || true
echo "ERC (excluding library-table warnings): $(grep '^\[' erc.rpt | grep -vc 'lib_symbol_issues\|footprint_link_issues')"
echo "DRC by type:"; grep '^\[' drc.rpt | sed 's/\]:.*/]/' | sort | uniq -c
$K pcb export svg --layers "B.Cu,F.Cu,F.SilkS,Edge.Cuts" --mode-single --page-size-mode 2 --exclude-drawing-sheet -o pcb.svg toto_washlet_ir.kicad_pcb >/dev/null 2>&1
rsvg-convert -w 1800 -b white pcb.svg -o pcb.png
