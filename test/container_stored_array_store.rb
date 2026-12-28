# An Array stored into a Hash or an Array takes a store of another kind
# read back out of it, and its other names see it.
a = [1]
h = {}
h[:x] = a
h[:x] << "aset"
p a
b = [1.5]
h2 = {}
h2.store(:x, b)
h2.each_value { |v| v << :store }
p b
c = [1]
h3 = {}
h3[:x] ||= c
h3[:x] << "or"
p c
d = [1]
h4 = {y: [2]}
h4.merge!(x: d)
h4[:x] << "merge"
p d, h4
e = [1]
h5 = Hash.new { |hash, key| hash[key] = e }
h5[:x] << "block"
p e, h5
f = [1]
h6 = Hash.new(f)
h6[:x] << "default"
p f, h6
by_number = {}
3.times { |i| by_number[i] = [i] }
by_number[1] << "number"
p by_number
g = [1]
rows = []
rows << g
rows[0] << "push"
p g, rows
i = [1]
more = [[2]]
more.push(i)
more.each { |r| r << "each" }
p i, more
j = [1]
joined = []
joined.concat([j])
joined[0] << "concat"
p j
k = [1]
$rows = []
$rows << k
$rows[0] << "global"
p k
TABLE = {}
l = [1]
TABLE[:x] = l
TABLE[:x] << "constant"
p l
class Registry
  def initialize = @lists = {}
  def add(key, list) = @lists[key] = list
  def put(key, x) = @lists[key] << x
end
m = [1]
registry = Registry.new
registry.add(:x, m)
registry.put(:x, "ivar")
p m
# a store of the Array's own kind
n = [1, 2]
same = {}
same[:x] = n
same[:x] << 3
p n, n.sum
o = [1]
filled = [nil, nil]
filled.fill(o)
filled[1] << "fill"
p o, filled
q = [1]
put = [[2], [3]]
put.insert(1, q)
put[1] << "insert"
p q, put
r = [1]
spliced = [[2], [3]]
spliced[0, 1] = [r]
spliced[0] << "splice"
p r, spliced

# a Range is a Hash's key, not a slice of it
ra = [1]
rb = [2]
ranges = {}
ranges.store(1..2, ra)
ranges[3..4] = rb
ranges.fetch(1..2) << "range"
ranges[3..4] << "range"
p ra, rb
rc = [3]
by_range = {}
by_range[5..6] = rc
by_range[5..6] << "read"
p rc

# the Hashes and the Arrays a splat brings
sa = [1]
hashes = [{ x: sa }]
merged = {}
merged.merge!(*hashes)
merged[:x] << "splat"
sc = [1]
lists = [[sc]]
joined = [[0]]
joined.concat(*lists)
joined[1] << "splat"
p sa, sc

# the same, stored into the splatted Array later
pa = [1]
pushed_hashes = []
pushed_hashes << { x: pa }
taken = {}
taken.merge!(*pushed_hashes)
taken[:x] << "pushed"
pb = [1]
pc = [2]
pushed_lists = []
pushed_lists.push([pb])
pushed_lists.concat([[pc]])
flat = []
flat.concat(*pushed_lists)
flat[0] << "pushed"
flat[1] << :pushed
p pa, pb, pc

# a default block with many answers
many = [1]
by_key = Hash.new do |h, k|
  case k
  when 0 then [0]
  when 1 then [1]
  when 2 then [2]
  when 3 then [3]
  when 4 then [4]
  when 5 then [5]
  when 6 then [6]
  when 7 then [7]
  when 8 then [8]
  when 9 then [9]
  when 10 then [10]
  when 11 then [11]
  when 12 then [12]
  when 13 then [13]
  when 14 then [14]
  when 15 then [15]
  when 16 then [16]
  when 17 then [17]
  else many
  end
end
by_key[50] << "leaf"
p many

# the answers of a block that fills or merges
qa = [1]
qb = [2]
filled = [[0], [0], [0]]
filled.fill { |i| next qa if i == 0; qb }
filled[0] << "filled"
filled[1] << :filled
qc = [1]
part = [[0], [0]]
part.fill(1) { qc }
part[1] << "filled"
qd = [1]
mapped = [[0], [0]]
mapped.map! { qd }
mapped[0] << "mapped"
qe = [1]
qf = [2]
merged = { x: [0], y: [0] }
merged.merge!({ x: [2], y: [3] }) { |k, _, _| k == :x ? qe : qf }
merged[:x] << "merged"
merged[:y] << :merged
p qa, qb, qc, qd, qe, qf

# a Hash pushed without braces, and a splat that hands on Arrays of Hashes
ra = [1]
rb = [2]
rest = { y: rb }
unbraced = []
unbraced.push(x: ra, **rest)
into = {}
into.merge!(*unbraced)
into[:x] << "unbraced"
into[:y] << :unbraced
rc = [1]
deep = []
deep.concat(*[[{ x: rc }]])
into = {}
into.merge!(*deep)
into[:x] << "deep"
p ra, rb, rc

# a `next` in the block: beside one of several values, of several values, and in a Hash's default
na = [1]
rows = [[0], [0]]
rows.fill { |i| next 2, 3 if i == 0; next na }
rows[1] << "next"
nb = [1]
rows = [[[0]], [[0]]]
rows.fill { |i| next nb, [2] if i == 0; [[3]] }
flat = [[0]]
flat.concat(*rows)
flat[1] << "several"
nc = [1]
more = [nc]
rows = [[[0]], [[0]]]
rows.fill { |i| next *more, [5] if i == 0; [[3]] }
flat = [[0]]
flat.concat(*rows)
flat[1] << "splat"
nd = [1]
ne = [2]
h = Hash.new { |s, k| next nd if k == :x; s[k] = ne }
h[:x] << "default"
h[:y] << :other
p na, nb, nc, nd, ne, h

# four containers down
rd = [1]
base = []
base.concat(*[[[{ x: rd }]]])
deep = []
deep.concat(*base)
into = {}
into.merge!(*deep)
into[:x] << "deeper"
p rd

# a block that answers the value of a slice's assignment, or a Hash written without braces
sa = [1]
rows = [[0], [0]]
rows.fill { x = [0]; x[0, 1] = sa }
rows[0] << "slice"
sb = [1]
sc = [2]
more = { y: sc }
rows = [{ x: [0] }]
rows.fill { next :x => sb, **more }
into = {}
into.merge!(*rows)
into[:x] << "hash"
into[:y] << :hash
p sa, sb, sc
