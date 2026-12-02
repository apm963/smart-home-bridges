#!/bin/sh
# usage: export.sh <workdir> <destdir>  (after build.sh)
set -e
W=$1; D=$2; K=/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli
cd "$W"; rm -rf gerb g.zip; mkdir gerb
$K pcb export gerbers -o gerb/ --layers "F.Cu,B.Cu,F.Mask,B.Mask,F.SilkS,B.SilkS,Edge.Cuts" toto_washlet_ir.kicad_pcb >/dev/null 2>&1
$K pcb export drill -o gerb/ --excellon-separate-th toto_washlet_ir.kicad_pcb >/dev/null 2>&1
rm -f gerb/*.gbrjob; (cd gerb && zip -q ../g.zip *)
$K sch export pdf -o schematic.pdf toto_washlet_ir.kicad_sch >/dev/null 2>&1
$K pcb render -o board.png --width 1568 --height 1232 --side top --perspective --rotate "-35,0,15" --zoom 0.9 toto_washlet_ir.kicad_pcb >/dev/null 2>&1
cp toto_washlet_ir.kicad_pcb toto_washlet_ir.kicad_sch toto_washlet_ir.kicad_sym toto_washlet_ir.kicad_pro fp-lib-table sym-lib-table schematic.pdf board.png "$D/"
cp pcb.png "$D/layout.png"; cp g.zip "$D/toto_washlet_ir-gerbers.zip"
cp toto_washlet_ir.pretty/*.kicad_mod "$D/toto_washlet_ir.pretty/"
$K pcb render -o board_top.png --width 1568 --height 1232 --side top --zoom 0.9 toto_washlet_ir.kicad_pcb >/dev/null 2>&1; cp board_top.png "$D/"
