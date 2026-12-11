# spinel: int64
# An Integer under %f is formatted exactly, as CRuby does: its digits and then
# the precision's zeros. Through a double, one past 2**53 printed a neighbour.
x = 9007199254740993
y = 9223372036854775807
puts format("%.1f", x)
puts format("%f", y)
puts sprintf("%f", -y - 1)
puts "%.2f|%d" % [x, 1]
puts format("%#.0f|%.0f|%+f|% f|", x, x, x, x)
puts format("%30.1f|%-30.1f|%030.1f|%-030.1f|", x, x, -x, x)
puts format("%*.*f|%-*f|", 22, 2, x, 10, 1)
a = [x, 1.5]
puts format("%f|%f", a[0], a[1])
puts format("%<k>.1f", k: x)
z = 2**70 + 1
puts format("%f|%.2f|%+30.1f|%030.1f", z, -z, z, -z)
puts format("%e|%g", x, x)
