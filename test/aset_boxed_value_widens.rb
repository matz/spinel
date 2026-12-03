# A value whose kind is decided at run time stored with []= into a typed
# Array widens it to the general Array, as a push << of such a value does:
# through a local, an ivar, a parameter, a global, a constant and a nested
# row. So does each push form (<<, push, append, unshift, prepend, insert,
# concat, a splat, fill) through a parameter: the caller's Array holds it.

H = {i: 7, r: Rational(1, 2), f: 1.5, c: Complex(1, 2), g: 2**70, s: "x", y: :y, k: Integer, n: nil}
KEYS = [:i, :r, :f, :c, :g, :s, :y, :k, :n]

def boxed(k)
  H[k]
end

# a local
KEYS.each do |k|
  a = [1, 2]
  a[0] = H[k]
  b = [1, 2]
  b << H[k]
  f = [1.5, 2.5]
  f[1] = boxed(k)
  s = ["a", "b"]
  s[0] = H[k]
  p [k, a, b, f, s]
end

# an ivar
class Box
  def initialize
    @a = [1, 2]
    @b = [1, 2]
  end

  def store(v)
    @a[1] = v
    @b << v
    [@a, @b]
  end
end
KEYS.each { |k| p Box.new.store(H[k]) }

# a parameter
def put(arr, v)
  arr[0] = v
  arr
end

KEYS.each { |k| p put([1, 2], H[k]) }

# a push through a parameter, each form
def shl(arr, v) = arr << v
def push(arr, v) = arr.push(v)
def append(arr, v) = arr.append(v)
def unshift(arr, v) = arr.unshift(v)
def prepend(arr, v) = arr.prepend(v)
def insert(arr, v) = arr.insert(1, v)
def concat(arr, v) = arr.concat([v])
def splat(arr, v) = arr.push(*[v])
def fill(arr, v) = arr.fill(v)
KEYS.each do |k|
  v = H[k]
  p [shl([1, 2], v), push([1, 2], v), append([1, 2], v), unshift([1, 2], v), prepend([1, 2], v)]
  a = [1, 2]
  insert(a, v)
  b = [1, 2]
  concat(b, v)
  d = [1, 2]
  splat(d, v)
  e = [1, 2]
  fill(e, v)
  p [a, b, d, e]
end

# a parameter boxed because its callers pass Arrays of several kinds: the
# caller's own Array takes the value
def put_any(arr, v)
  arr[0] = v
end
ia = [1, 2]
put_any(ia, H[:r])
sa = ["a", "b"]
put_any(sa, H[:y])
fa = [1.5, 2.5]
put_any(fa, H[:s])
p [ia, sa, fa]

# a global and a constant
$g = [1, 2]
$g[0] = H[:r]
p $g
T = [1, 2]
T[1] = H[:s]
p T

# a nested row
KEYS.each do |k|
  t = [[1, 2], [3, 4]]
  t[1][0] = H[k]
  u = [[1, 2], [3, 4]]
  u[1] << H[k]
  p [t, u]
end

# an Integer value keeps the Array of Integers, a computed one under
# --int-overflow=promote too
x = ARGV.size + 7
z = [1, 2]
z[0] = x + 1
z[1] = z[0] * 3
p z
fl = [1.5, 2.5]
fl[0] = x + 1
p fl
p put([1, 2], x * 2)

# under --int-overflow=promote a Float computed from boxed Integers keeps
# the Array of Floats
fz = [0.5, 1.5]
fz[0] = (x - 2) * 0.5
fz[1] = fz[0] / (x + 1)
p fz

# a value read out of a constant Hash, a general Array or a block parameter
# widens only when one of its sources is of another kind
TBL = {a: [1, 2], b: [3, Rational(1, 2)]}
ra = [1, 2]
ra[0] = TBL[:a][1]
rb = [1, 2]
rb[0] = TBL[:b][1]
mixed = [1, "s", 2.5]
rc = [0, 0, 0]
mixed.each_with_index { |e, i| rc[i] = e }
rd = [0, 0]
[[1, 2]].each { |i, b| rd[i] = b }
p [ra, rb, rc, rd]

# a value handed on through a Method object an Array holds
class Mem
  attr_reader :ram

  def initialize
    @ram = [0] * 4
    @store = [nil] * 4
    4.times { |a| @store[a] = method(:poke) }
  end

  def poke(addr, data)
    @ram[addr] = data
  end

  def store(addr, v) = @store[addr][addr, v]
end
mm = Mem.new
mm.store(1, H[:r])
mm.store(2, 5)
p mm.ram

# ... passed as a block (`each(&m)`)
class Sink
  attr_reader :buf

  def initialize
    @buf = [0, 0]
  end

  def put(v)
    @buf[0] = v
  end

  def fill(src) = src.each(&method(:put))
end
sk = Sink.new
sk.fill([H[:r]])
p sk.buf

# a store through a local that aliases the Array, and through a
# parameter, read back out of the Array (through a Hash, boxed)
al = Array.new(2, 1)
bl = al
bl[0] = H[:y]
abox = {k: al}
rl = [0]
rl[0] = abox[:k][0]
def setp(a, v) = a[1] = v
pa = [1, 2]
setp(pa, H[:f])
rp = [0]
rp[0] = pa[1]
p [al, rl, pa, rp]
