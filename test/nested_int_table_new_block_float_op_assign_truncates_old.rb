z = Array.new(2) { [0, 0] }
z[1][0] -= 1.5
p z
m = Array.new(2) { Array.new(2, 0) }
m[0][1] += 0.5
p m
r = (0...2).map { [0, 0] }
r[0][0] += 0.5
p r
