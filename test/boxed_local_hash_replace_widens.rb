# replace(other) through a boxed local stores other's keys and values into
# the Hash the local holds, which widens where it is built
g = { "a" => 1 }
g = nil if ARGV.size > 99
g.replace({ b: 2 })
p g
h = { "a" => 1 }
k = h
k = nil if ARGV.size > 99
k.replace({ b: "x" })
p h
