# A Hash that may also be another kind of value, replaced through the box with a Hash carrying a default block,
# keeps the block: the Hashes it can be are the general Hash where they are built.
def rp(h, o) = h.replace(o.merge({}))
h = { a: 1 }
h = [1] if ARGV.size > 9
rp(h, Hash.new { |x, k| x[k] = [] })
p h[:x]
p h

def take(h, o) = h.replace(o)
def take_copy(h, o) = h.replace(o.dup)
g = { "a" => 1 }
g = [2] if ARGV.size > 9
take(g, Hash.new { |x, k| "no #{k}" })
p g["q"]
p g
g2 = { 1 => 2 }
g2 = "s" if ARGV.size > 9
take_copy(g2, Hash.new { |x, k| k * 2 })
p g2[21]

# through a second method that passes the box on
def relay(h, o) = take(h, o)
r = { a: "x" }
r = nil if ARGV.size > 9
relay(r, Hash.new { |x, k| k.to_s * 2 })
p r[:ab]

# at the top level
t = { a: 1 }
t = [3] if ARGV.size > 9
t.replace(Hash.new { |x, k| x[k] = 0 }.merge(t))
p t[:n]
p t

# a default value and no default
d = { a: 1 }
d = [1] if ARGV.size > 9
rp(d, Hash.new(5))
p d[:x]
e = { a: 1 }
e = [1] if ARGV.size > 9
take(e, { b: 2 })
p e
p e[:x]

# an Array through the same method is replaced as an Array
arr = [1, 2]
arr = { z: 1 } if ARGV.size > 9
take(arr, [3])
p arr
