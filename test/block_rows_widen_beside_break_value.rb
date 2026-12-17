# Rows a block builds stay the Array's rows when the block may break with
# another value: a store of another kind into a row widens it.
g = Array.new(2) { break nil if ARGV.size > 99; [0, 0] }
g[0][1] += 0.5
p g
h = (1..2).map { break {} if ARGV.size > 99; [0, 0] }
h[0] << 0.5
p h
k = Array.new(2) { break 1 if ARGV.size > 99; [0, 0] }
def bump(t) = t[0][1] += 0.5
bump(k)
p k
m = Array.new(2) { case ARGV.size when 99 then break {} end; [1, 2] }
m[1] << "s"
p m
b = Array.new(3) { |i| break :done if i == 1; [i, i] }
p b
