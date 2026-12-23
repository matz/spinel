# fill with a block whose value is boxed with no kind known, `i * 0.5` of
# a block parameter reassigned a String on a path not taken: the Float it
# answers widens the Integer Array, as a store of it does.
c = [1, 2]
c.fill { |i| i = "s" if ARGV.size > 99; i * 0.5 }
p c
x = ARGV.size > 99 ? "s" : 1
d = [1, 2, 3]
d.fill(1) { |i| x * 0.5 }
p d
e = [1, 2]
e.fill { |i| i = "s" if ARGV.size > 99; i * 2 }
p e
