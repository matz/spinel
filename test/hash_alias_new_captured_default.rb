H = Hash
x = 1
h = H.new(x)
x = 2
p h.default, h.default(:a), h[:a], h.values_at(:a, :b)

def seed
  p :seed
  7
end
g = H.new(seed)
p g.default, g.default_proc
p H.new(seed).default(p(:key))
