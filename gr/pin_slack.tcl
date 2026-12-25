# pin_slack.tcl -- the end of gr/routed_grad.py's OpenROAD script (HISTORY_COST_SWEEP.md Part 308): every net pin's worst
# setup slack (ns) on a routed solution, "<pin or port name>\t<slack>" per line. The lines before it, up to setRC.tcl,
# are gr/timing_slack.tcl's own. ROUTE and OUT come from the environment.
read_global_route_segments $::env(ROUTE)
estimate_parasitics -global_routing
puts "ROUTE $::env(ROUTE)"
report_tns
report_wns
set f [open $::env(OUT) w]
set written 0
set untimed 0
foreach pin [concat [get_pins *] [get_ports *]] {
  if {[catch {set s [get_property $pin slack_max]}] || ![string is double -strict $s]} { incr untimed; continue }
  puts $f "[get_full_name $pin]\t$s"
  incr written
}
close $f
puts "PINSLACKS $written UNTIMED $untimed"
