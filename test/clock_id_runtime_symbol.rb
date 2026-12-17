# Process.clock_gettime / clock_getres with a clock id the run gives: a
# Symbol in a local or a box names the clock, an unknown one is EINVAL.
c = :CLOCK_MONOTONIC
p Process.clock_gettime(c).class
p Process.clock_gettime(c, :nanosecond).class
u = :millisecond
p Process.clock_gettime(c, u).class
p Process.clock_getres(c).class
b = [:CLOCK_REALTIME, 1][0]
p Process.clock_gettime(b).class
i = [Process::CLOCK_MONOTONIC, :x][0]
p Process.clock_gettime(i).class
f = :FOO
p((Process.clock_gettime(f) rescue $!))
p((Process.clock_getres(:BAR) rescue $!))
s = ["x", 1][0]
p((Process.clock_gettime(s) rescue $!))
d = :CLOCK_PROCESS_CPUTIME_ID
p Process.clock_gettime(d, :float_millisecond).class
