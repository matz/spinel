# `h.default = x` on a Hash read out of a mixed Array, with x an Integer or a
# Float that may be nil: the setter's value keeps its nil.
h = [{}, 1][0]
x = 2
x = nil if ARGV.size > 99
h.default = x
p h[:a]
g = [{}, 1][0]
y = 2.5
y = nil if ARGV.size > 99
g.default = y
p g[:b]
k = [Hash, 1][0].new
k.default = x
p k[:c]
z = nil if ARGV.size > 99
z = 3 if ARGV.empty?
w = [{}, 1][0]
v = (w.default = z)
p v, w[:d]
n = nil
n = 4 if ARGV.size > 99
w.default = n
p w[:e]
