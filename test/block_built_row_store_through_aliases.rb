grid = Array.new(2) { [0, 0] }
retained = grid[0]
first = grid
second = first
table = second
table[0][0] += 0.5
p grid, retained, retained.equal?(grid[0])
other = Array.new(2) { [0, 0] }
held = other[0]
a = other
b = a
rows = b
rows.each { |row| row[1] += 0.25 }
p other, held, held.equal?(other[0])

ints = Array.new(2) { [1, 2] }
same = ints
same[0][0] += 2
p ints
