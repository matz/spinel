# Array#cycle checks the length on each round: a block that empties the
# Array ends the walk, and cycle answers nil.
a = [0, 1, 2]
p a.cycle { a.clear }
b = [1, 2, 3]
seen = []
p b.cycle { |x| seen << x; b.shift }
p seen
c = %w[x y]
n = 0
p c.cycle(5) { n += 1; c.pop }
p n
p [].cycle { raise "never" }
d = [1, 2]
p d.cycle(2) { }
