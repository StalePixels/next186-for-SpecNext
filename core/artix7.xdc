# Next186 for SpecNext: the PC's own timing on the KS2 (Issue 4) and the KS3
# (Issue 5). The shell has the pins and the clocks.
#
# The CPU's registers load at most every second clock, so their paths have two bus
# clocks (cpu_mem.v).
set cpu [get_cells -hierarchical -filter {IS_SEQUENTIAL && NAME =~ */cpu_unit/cpu/*}]
set bus [get_property PERIOD [get_clocks -of_objects [get_pins -hierarchical -filter {NAME =~ */cpu_unit/cpu/SRST_reg/C}]]]
set_max_delay -from $cpu [expr {2 * $bus}]
