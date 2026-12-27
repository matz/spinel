# The value of a send by a run-time name handed on as a block argument: a Symbol it
# answers is its method's proc, as a Symbol literal's is.
h = { x: :succ }
n = [:fetch, :itself][ARGV.size]
p [1, 2].map(&h.public_send(n, :x))
s = h.public_send((ARGV.empty? ? :fetch : :itself), :x)
p [1, 2].map(&s)
p [1, 2].map(&h.public_send([:fetch, :itself][ARGV.size], :x))
g = { x: ->(v) { v * 3 } }
p [1, 2].map(&g.send([:fetch, :itself][ARGV.size], :x))
