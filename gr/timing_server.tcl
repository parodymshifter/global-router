# timing_server.tcl -- a long-lived OpenROAD session for gr/timing_loop.py --session (HISTORY_COST_SWEEP.md Part 227, #2).
# The contest evaluation flow is loaded once (as in timing_slack.tcl); then commands come one per line on stdin, and
# each is answered on stdout by one line "DONE <command> ok" or "DONE <command> error <message>". Needs the patched
# OpenROAD (replace_global_route_segments; openroad/grt_replace_segments.bsd3.patch). Run from the evaluation folder.
#   LOAD <route>               read the first route and estimate its parasitics (once per session)
#   REPLACE <diff route>       replace the nets in <diff route> (their parasitics re-estimated, timing invalidated)
#   SCORE <out>                write report_tns, report_wns and report_power, as the one-shot scripts print them
#   SLACK <slack out> <out>    the failing-path walk of timing_slack.tcl: "<net> <slack ns>" per net to <slack out>,
#                              its SKIPPEDPATHS / BADPOINTS / SLACKBANDS / SLACKNETS lines to <out>
#   QUIT
# From DESIGN_NAME to setRC.tcl this is timing_slack.tcl's text, line for line (gr/timing_loop.py --selftest checks it).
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
# ---- the session (Part 227, #2) ----
proc take_path {p} {
  # as timing_slack.tcl's take_path (Part 215: an unnamed point is skipped and counted, not its whole path)
  upvar #0 worst worst skipped skipped badpts badpts
  if {[catch {set s [get_property $p slack]; set pts [get_property $p points]}]} { incr skipped; return }
  foreach pt $pts {
    if {[catch {
      set pin [get_property $pt pin]
      set n [get_nets -quiet -of_objects $pin]
      set nm [get_full_name $n]
    }] || $nm eq ""} { incr badpts; continue }
    if {![dict exists $worst $nm] || $s < [dict get $worst $nm]} { dict set worst $nm $s }
  }
}
proc slack_walk {slack_out out} {
  # as timing_slack.tcl's walk, SLACK_BANDS included (Part 189)
  global worst skipped badpts
  set worst [dict create]
  set skipped 0
  set badpts 0
  set lines [list]
  set wns_ui [sta::time_sta_ui [sta::worst_slack_cmd max]]
  if {[info exists ::env(SLACK_BANDS)] && $::env(SLACK_BANDS) > 1 && $wns_ui < 0.0} {
    set K $::env(SLACK_BANDS)
    set edges [list -1e+30]
    for {set k 1} {$k < $K} {incr k} { lappend edges [expr {$wns_ui / pow(2.0, $k)}] }
    lappend edges 0.0
    set seen [dict create]
    set taken 0
    for {set i 0} {$i < $K} {incr i} {
      set paths [find_timing_paths -path_delay max -group_count 100000000 -endpoint_count 1 \
                   -slack_min [lindex $edges $i] -slack_max [lindex $edges [expr {$i + 1}]]]
      foreach p $paths {
        set key "[get_full_name [get_property $p endpoint]] [get_property $p endpoint_clock]"
        if {[dict exists $seen $key]} { continue }
        dict set seen $key 1
        incr taken
        take_path $p
      }
      unset paths
    }
    lappend lines "SLACKBANDS $K paths $taken"
  } else {
    foreach p [find_timing_paths -path_delay max -group_count 100000000 -endpoint_count 1 -slack_max 0.0] {
      take_path $p
    }
  }
  lappend lines "SKIPPEDPATHS $skipped BADPOINTS $badpts"
  set f [open $slack_out w]
  dict for {nm s} $worst { puts $f "$nm $s" }
  close $f
  lappend lines "SLACKNETS [dict size $worst]"
  set f [open $out w]
  puts $f [join $lines "\n"]
  close $f
}
set loaded 0
puts "READY"
flush stdout
while {[gets stdin line] >= 0} {
  set cmd [lindex $line 0]
  set arg [lrange $line 1 end]
  if {$cmd eq "QUIT"} { break }
  set err [catch {
    switch -- $cmd {
      LOAD {
        if {$loaded} { error "a route is already loaded: use REPLACE" }
        read_global_route_segments [lindex $arg 0]
        estimate_parasitics -global_routing
        set loaded 1
      }
      REPLACE {
        if {!$loaded} { error "no route loaded: LOAD first" }
        replace_global_route_segments [lindex $arg 0]
      }
      SCORE {
        if {!$loaded} { error "no route loaded: LOAD first" }
        # Part 243: written through the report's file redirect, never with_output_to_variable. That one ends in
        # dbStaReport::redirectStringEnd -> stringPrintTmp, which for a string longer than its temporary-string slot
        # (report_power's ~1 KB) frees the slot's buffer but leaves the slot pointing at it; the ring of 256 slots
        # hands it out again later and the next temporary string (a net name, in the slack walk) is written into
        # freed memory. AddressSanitizer: heap-use-after-free. Linux crashed on it (signal 11); macOS happened not to.
        sta::redirect_file_begin [lindex $arg 0]
        set rerr [catch { report_tns; report_wns; report_power } rmsg]
        sta::redirect_file_end
        if {$rerr} { error $rmsg }
      }
      SLACK {
        if {!$loaded} { error "no route loaded: LOAD first" }
        slack_walk [lindex $arg 0] [lindex $arg 1]
      }
      default { error "unknown command" }
    }
  } msg]
  if {$err} {
    puts "DONE $cmd error [string map {"\n" " "} $msg]"
  } else {
    puts "DONE $cmd ok"
  }
  flush stdout
}
