g = Array.new(2) { [0, 0] }
g.each_with_index { |row, i| row[i] += 0.5 }
p g
g2 = (1..2).map { [0, 0] }
g2.each { |row| row[0] += 0.25 }
p g2
def bump(t) = t[0][1] += 0.5
g3 = Array.new(2) { [0, 0] }
bump(g3)
p g3
g4 = Array.new(2) { Array.new(2, 0) }
g4.each { |row| row[1] += 0.5 }
p g4
g5 = Array.new(2) { [1, 2] }
g5.map { |row| row[0] *= 2 }
p g5
g = Array.new(2) { [0, 0] }
g.each { |row| row[1] += 0.5 }
p g
