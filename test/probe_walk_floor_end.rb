out = []
x = -3r / 2
# probe: body
(-5..x).each { |i| out << i }
out << (-5..x).sum
out.concat((-5..x).map { |i| i })
# probe: after
p out
