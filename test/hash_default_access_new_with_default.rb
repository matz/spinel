# `default` on a local built by Hash.new with a default, ahead of default_proc=
h = Hash.new(42)
h.default_proc = Proc.new { 6 }
p h.default
p h.default_proc.call
p h[:a]

g = Hash.new("x")
p g.default
g.default_proc = lambda { |_, k| "#{k}!" }
p g[:b]

sized = Hash.new(1, capacity: 8)
p sized.default
sized.default_proc = proc { 2 }
p sized[:c]

def read(hash)
  i = Hash.new(5)
  p i.default
  i.default_proc = proc { 7 }
  p i[hash]
end
read(:d)

# without default_proc= the local is left as it was: a store by another name
# may give it keys of any kind
j = Hash.new(-1)
p j.default
j.replace({ 2 => 3 })
p j
k = Hash.new(-1)
p k.default
pair = [k, 5]
pair[0][1] = 2
p k
l = Hash.new(-1)
l.default = 8
o = { in: l }
o[:in]["k"] = 1
p l, l["z"]

# with default_proc= the local is a Hash of any keys: a store by another
# name keeps its key and the proc stays
m = Hash.new([])
p m.default
m.default_proc = nil
n = m
n[[1]] = 2
p m
q = Hash.new([])
q.default_proc = proc { 6 }
w = { in: q }
w[:in]["k"] = 1
p q, q["z"]
r = Hash.new(-1)
p r.default
r.default_proc = proc { 3 }
r.replace({ 2 => 3 })
p r, r[9]
