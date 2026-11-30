# --exceptions=abort on the host (exceptions-abort-test): a raise prints
# `Class: message` after what the program wrote, runs no at_exit hook and
# traps; with -g the full report comes first and the hook runs.
at_exit { puts "at_exit ran" }
puts "before"
x = ARGV.size + 7
raise ArgumentError, "bad value #{x}"
