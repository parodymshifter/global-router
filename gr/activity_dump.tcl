# timing_loop.tcl -- the contest evaluation flow (load the design, NanGate45 setRC.tcl), then for each route
# in ROUTES: read_global_route_segments, estimate_parasitics -global_routing, tns / wns / power; and the
# contest endpoint count (registers + outputs). Run from the evaluation folder (timing_loop.py does).

set DESIGN_NAME $::env(DESIGN)
proc load_design {libs lefs def sdc} {
  foreach libFile $libs {
    read_liberty $libFile
  }

  foreach lef $lefs {
    read_lef $lef
  }

  read_def $def
  read_sdc $sdc

}


set libdir "./NanGate45/lib"
set lefdir "./NanGate45/lef"

set LIB_FILES "
    ${libdir}/NangateOpenCellLibrary_typical.lib \
    ${libdir}/fakeram45_256x16.lib \
    ${libdir}/fakeram45_256x32.lib \
    ${libdir}/fakeram45_256x64.lib \
    ${libdir}/fakeram45_32x32.lib \
    ${libdir}/fakeram45_128x256.lib \
    ${libdir}/fakeram45_128x116.lib \
    ${libdir}/fakeram45_128x32.lib \
    ${libdir}/fakeram45_256x48.lib \
    ${libdir}/fakeram45_512x64.lib \
    ${libdir}/fakeram45_64x62.lib \
    ${libdir}/fakeram45_64x64.lib \
    ${libdir}/fakeram45_64x124.lib \
    "

set LEF_FILES "
    ${lefdir}/NangateOpenCellLibrary.tech.lef \
    ${lefdir}/NangateOpenCellLibrary.macro.mod.lef \
    ${lefdir}/fakeram45_256x16.lef \
    ${lefdir}/fakeram45_256x32.lef \
    ${lefdir}/fakeram45_256x64.lef \
    ${lefdir}/fakeram45_32x32.lef \
    ${lefdir}/fakeram45_128x256.lef \
    ${lefdir}/fakeram45_128x116.lef \
    ${lefdir}/fakeram45_128x32.lef \
    ${lefdir}/fakeram45_256x48.lef \
    ${lefdir}/fakeram45_512x64.lef \
    ${lefdir}/fakeram45_64x62.lef \
    ${lefdir}/fakeram45_64x64.lef \
    ${lefdir}/fakeram45_64x124.lef \
    "

set sta_report_default_digits 8

### SET DESIGN ###
# set DESIGN_NAME ariane
set DESIGN_DIR [expr {[info exists ::env(DESIGN_DIR)] ? $::env(DESIGN_DIR) : "./benchmarks/"}]
set DEF_FILE "${DESIGN_DIR}/${DESIGN_NAME}/${DESIGN_NAME}.def"
set DESIGN_DIR [expr {[info exists ::env(DESIGN_DIR)] ? $::env(DESIGN_DIR) : "./benchmarks/"}]
set DEF_FILE "${DESIGN_DIR}/${DESIGN_NAME}/${DESIGN_NAME}.def"
set SDC_FILE "${DESIGN_DIR}/${DESIGN_NAME}/${DESIGN_NAME}.sdc"
load_design $LIB_FILES $LEF_FILES $DEF_FILE $SDC_FILE
source "./NanGate45/setRC.tcl"
# ---- activity_dump.tcl (HISTORY_COST_SWEEP.md Part 245): per net, its driver's switching activity and its wire and pin
# capacitance on one routed solution, for gr/power_mult.py. Run from the evaluation folder with the contest's OpenROAD:
#   DESIGN=<name> DESIGN_DIR=<folder of design folders> ROUTE=<route_segments> OUT=<table.tsv> openroad -exit activity_dump.tcl
# Everything above is gr/timing_loop.tcl's text (the contest's evaluation setup) up to setRC.tcl. ----
read_global_route_segments $::env(ROUTE)
estimate_parasitics -global_routing
report_power
set corner [sta::cmd_corner]
set f [open $::env(OUT) w]
puts $f "net\tdriver\tactivity\tduty\torigin\twire_fF\tpin_fF\tnsinks"
set n 0; set nodrv 0
foreach net [get_nets *] {
  set drv ""
  foreach p [get_pins -quiet -of_objects $net -filter "direction == output"] { set drv $p; break }
  if {$drv eq ""} { foreach p [get_ports -quiet -of_objects $net -filter "direction == input"] { set drv $p; break } }
  if {$drv eq "" || [catch { set a [get_property $drv activity] }]} { incr nodrv; continue }
  set w [$net wire_capacitance $corner max]
  set c [$net pin_capacitance $corner max]
  set ns [expr {[llength [get_pins -quiet -of_objects $net]] + [llength [get_ports -quiet -of_objects $net]] - 1}]
  puts $f "[get_full_name $net]\t[get_full_name $drv]\t[lindex $a 0]\t[lindex $a 1]\t[lindex $a 2]\t[expr {$w * 1e15}]\t[expr {$c * 1e15}]\t$ns"
  incr n
}
close $f
puts "A0NETS $n NODRIVER $nodrv"
