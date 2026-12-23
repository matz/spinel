# An empty literal handed to a call on a boxed value that may be a Proc is
# built as the general Array (or Hash), as a Proc's own call builds it
g = ->(acc) { acc.push(1) }
s = ->(acc) { acc.concat(["x"]) }
p s.call([])
ne = [9]
r = g.call(ne)
s = "s" if ARGV.size > 99
p r
t = ->(h) { h["k"] = :v; h }
t = 0 if ARGV.size > 99
p t.call({})
