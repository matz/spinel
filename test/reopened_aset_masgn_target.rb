# A reopened Array#[]= or Hash#[]= runs for an index target of a multiple
# assignment, as it runs for a single `a[i] = v`, once its def has run.
a = [0, 0, 0]
a[1], a[2] = 7, 8
p a

class Array
  def []=(i, v)
    puts "aset #{i}"
    fill(v, i, 1)
    :ret
  end
end

a[0] = 1
a[1], a[2] = 7, 8
x, a[0] = 1, 2
a[0], a[1] = a[1], a[0]
for a[2] in [5] do end
p a, x
r = (a[0], a[1] = 5, 6)
p r
s = ["a", "b"]
s[0], s[1] = s[1], s[0]
p s
f = [1.5, 2.5]
f[0], f[1] = nil, 3.5
p f

class Hash
  def []=(k, v)
    puts "set #{k}"
    store(k, v)
  end
end

h = {}
h[:a] = 1
x, h[:m] = 1, 2
h[:w], y = 3, 4
h[:p], h[:q] = [5, 6]
p h
k = {"s" => 1}
k["t"], k["u"] = 2, 3
p k
w = [h, [1]][ARGV.size]
w[:b], w[:c] = 1, 2
p h
# (a boxed receiver: both reopened []= methods are defined before the target)
v = [a, "s"][ARGV.size]
v[1], v[2] = 3, 4
p a

# a key that has no C value of its own (nil) beside an Array key
g = {}
g[[1]], g[nil] = 5, 6
p g
S = Struct.new(:x)
e = {}
e[S.new(1)], e[nil] = 1, 2
e[{}], e[{b: [1]}] = 3, 4
p e
