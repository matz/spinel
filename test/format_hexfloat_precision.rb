# format's %a with a precision rounds the hex digits as CRuby's __hdtoa
# does: half to even, a carry moved into the exponent, a denormal
# normalized, and a precision of 13 rounded to 51 bits.
p format("%.0a", 1.5)
p format("%.0a", 0.75)
p format("%.1a", 0.999999)
p format("%.11a", 6.03823)
p format("%a", 6.03823)
p format("%.0a", 3.5), format("%.0a", 2.5), format("%.1a", 1.09375), format("%.1a", 1.03125)
p format("%10.3a", 1e-310), format("%a", 5e-324), format("%.2A", -0.1)
p format("%+03.13A", 9.816857958488787e-297), format("%-.13A", 78078.65001190446)
p format("%.0a", 0.0), format("%#.0a", 1.0), format("%.3a", -0.0), format("%.16a", 1.0)
p format("%010.2a", 1.5), format("%-10.2a|", 1.5), format("% .1a", 2.0), format("%+a", 1.0)
p format("%a", Float::INFINITY), format("%a", -Float::INFINITY), format("%.2a", Float::NAN)
