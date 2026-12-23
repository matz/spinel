def y(v) = yield(v)
y("emi") { |v| v } if ARGV.size > 99
a = [[1, 2], [3, 4]]
a.each { |r| c = r; c << y(2.5) { |v| v } }
p a
