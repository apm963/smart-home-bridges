// Enclosure for the toto_washlet_ir circuit board (pcb/, 72 x 54 mm).
//
// Two printed parts and four M3 x 10 or M3 x 12 screws. The screws go in from
// underneath, through the base and the board's mounting holes, and thread into
// the lid's pillars, so the board is clamped between the two parts.
//
// Print the base as it stands and the lid upside down. No supports.
//
// Export:  openscad -D 'part="base"' -o base.stl enclosure.scad
//          openscad -D 'part="lid"'  -o lid.stl  enclosure.scad
//
// Coordinates follow the board: x to the right, the board's top edge (USB) at
// y = 0 and its bottom edge at y = -54, z = 0 at the underside of the board.

/* [What to draw] */
part = "assembly";       // "base", "lid", "assembly" or "exploded"
// Path of an STL of the populated board, for the assembly views only
board_stl = "";

/* [Options] */
// How the XIAO is mounted: "socket", "direct" (soldered on its pin headers) or "both"
xiao_mount = "both";
// Heat-set M3 inserts in the lid pillars, instead of screws cutting their own thread
heat_set_inserts = false;

/* [Board] */
board = [72, 54, 1.6];
board_r = 3;
holes = [[4, 4], [68, 4], [4, 50], [68, 50]];   // x, distance from the top edge

/* [Shell] */
clearance = 0.6;         // board edge to wall
wall = 2.0;
floor_t = 2.0;
roof_t = 2.0;
under = 3.5;             // room under the board for the solder joints
above = 23;              // room over the board: the servo plug and its cable are the tallest
seam_above = 3.0;        // the parts meet this far over the board, on the IR LED's axis
lip_t = 0.9;             // the base's locating lip
lip_h = 1.6;
fit = 0.2;               // gap between lip and lid

/* [Screws] */
post_d = 9;             // under the board
pillar_d = 7;           // over the board
screw_clear_d = 3.4;
head_d = 6.5;
head_depth = 3.0;
thread_d = 2.7;          // M3 cutting its own thread in the plastic
thread_depth = 12;
insert_d = 4.1;
insert_depth = 5.5;

$fn = 48;
eps = 0.01;
seam = board.z + seam_above;
z_floor = -under - floor_t;
z_ceiling = board.z + above;
z_top = z_ceiling + roof_t;

// ---- outline helpers ----
module outline(grow) {
  r = board_r + grow;
  hull() for (x = [board_r, board.x - board_r], y = [-board_r, -board.y + board_r])
    translate([x, y]) circle(r);
}
module slab(grow, z1, z2) { translate([0, 0, z1]) linear_extrude(z2 - z1) outline(grow); }
module at_holes() { for (h = holes) translate([h.x, -h.y, 0]) children(); }

// ---- openings, cut from both parts ----
// A box through one wall. side: "left", "right", "top" (USB edge) or "bottom".
// a1..a2 run along the wall (x, or distance from the top edge), z1..z2 are heights.
module wall_cut(side, a1, a2, z1, z2) {
  d = wall + clearance + 1;
  if (side == "left")   translate([-d, -a2, z1]) cube([d + 0.3, a2 - a1, z2 - z1]);
  if (side == "right")  translate([board.x - 0.3, -a2, z1]) cube([d + 0.3, a2 - a1, z2 - z1]);
  if (side == "top")    translate([a1, -0.3, z1]) cube([a2 - a1, d + 0.3, z2 - z1]);
  if (side == "bottom") translate([a1, -board.y - d, z1]) cube([a2 - a1, d + 0.3, z2 - z1]);
}

usb_lo = xiao_mount == "socket" ? 9.7 : 1.2;    // heights over the board
usb_hi = xiao_mount == "direct" ? 9.6 : 18.1;

module openings() {
  top = board.z;
  // IR LED: lies flat with its axis 3 mm over the board, 14.27 mm from the top edge
  translate([-wall - clearance - 1, -14.27, top + 3]) rotate([0, 90, 0]) cylinder(d = 6, h = wall + 1.5);
  // IR receiver
  wall_cut("left", 21.2, 27.9, top + 1.5, top + 11.5);
  // USB-C plug, centred on the XIAO
  wall_cut("top", 38 - 6.75, 38 + 6.75, top + usb_lo, top + usb_hi);
  // seat port wires (J2) and 5 V wires (J1)
  wall_cut("bottom", 9.5, 18.9, top + 1.5, top + 8);
  wall_cut("bottom", 50.5, 59.9, top + 1.5, top + 8);
  // servo cable (J3)
  wall_cut("right", 28.3, 37.3, seam, top + 13);
}

// ---- parts ----
module base() {
  difference() {
    union() {
      difference() {
        slab(clearance + wall, z_floor, seam);
        slab(clearance, -under, seam + eps);
      }
      difference() {       // locating lip
        slab(clearance + lip_t, seam - eps, seam + lip_h);
        slab(clearance, seam - 1, seam + lip_h + 1);
      }
      at_holes() translate([0, 0, -under - eps]) cylinder(d = post_d, h = under + eps);
    }
    at_holes() {
      translate([0, 0, z_floor - 1]) cylinder(d = screw_clear_d, h = floor_t + under + 2);
      translate([0, 0, z_floor - eps]) cylinder(d = head_d, h = head_depth);
    }
    openings();
  }
}

module lid() {
  lip_top = seam + lip_h + 0.4;
  difference() {
    union() {
      difference() {
        slab(clearance + wall, seam, z_top);
        slab(clearance, seam - 1, z_ceiling);
        slab(clearance + lip_t + fit, seam - 1, lip_top);
      }
      // pillars down to the board, tied to the walls above the lip
      intersection() {
        slab(clearance + wall / 2, board.z, z_ceiling + eps);
        union() {
          at_holes() translate([0, 0, board.z]) cylinder(d = pillar_d, h = above + eps);
          for (h = holes) {
            sx = h.x < board.x / 2 ? -1 : 1;
            sy = h.y < board.y / 2 ? 1 : -1;
            translate([h.x, -h.y, lip_top + 1]) {
              translate([sx > 0 ? 0 : -h.x - 2, -1, 0]) cube([(sx > 0 ? board.x - h.x : h.x) + 2, 2, z_ceiling - lip_top]);
              translate([-1, sy > 0 ? 0 : -(board.y - h.y) - 2, 0]) cube([2, (sy > 0 ? h.y : board.y - h.y) + 2, z_ceiling - lip_top]);
            }
          }
        }
      }
    }
    at_holes() translate([0, 0, board.z - eps]) {
      cylinder(d = thread_d, h = thread_depth);
      if (heat_set_inserts) cylinder(d = insert_d, h = insert_depth);
    }
    openings();
  }
}

// ---- stand-ins for the assembly views ----
module board_model() {
  if (board_stl != "") color("seagreen") import(board_stl);
  else color("seagreen") slab(0, 0, board.z);
  // the XIAO, which has no model in the board's STL: 21 x 17.8 mm, USB flush with the edge
  for (m = xiao_mount == "both" ? ["direct", "socket"] : [xiao_mount]) {
    z = board.z + (m == "direct" ? 2.54 : 11.04);
    color(m == "direct" ? "dimgray" : "gray") {
      translate([38 - 8.9, -22.5, z]) cube([17.8, 21, 1.2]);
      translate([38 - 4.5, -7.3, z + 1.2]) cube([9, 7.3, 3.2]);
    }
  }
}

if (part == "base") base();
if (part == "lid") translate([0, 0, z_top]) rotate([180, 0, 0]) lid();   // roof down, ready to print
if (part == "assembly") { color("gainsboro") base(); board_model(); color("lightsteelblue", 0.45) lid(); }
if (part == "exploded") {
  color("gainsboro") base();
  translate([0, 0, 22]) board_model();
  translate([0, 0, 62]) color("lightsteelblue") lid();
}
