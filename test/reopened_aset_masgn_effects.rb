# A reopened Hash#[]= as a multiple-assignment target runs user code: the
# right side is read before the writer changes it, and a short right side
# gives nil to the last target.
class Hash
  def []=(k, v)
    $values[1] = 99 if $values
    store(k, v)
  end
end
$values = [10, 20]
h = {}
h[:a], x = $values
p h, x

$values = nil
h = {}
w = [h, "s"][ARGV.size]
values = [1]
w[:a], w[:b] = values
p h
f = {}
f[:x], f[:y] = [1.5]
p f

# a nil key beside an Integer, Float, Symbol, String, Struct, Array or true key
def key = 1
def fkey = 1.5
h = {}
h[key()], h[nil] = 5, 6
p h
g = {}
g[nil], g[key()] = 7, 8
p g
f = {}
f[fkey()], f[nil] = 1, 2
p f
s = {}
s[:a], s[nil] = 1, 2
p s
t = {}
t["x"], t[nil] = 1, 2
p t
S = Struct.new(:x)
e = {}
e[S.new(1)], e[nil] = 1, 2
p e
a = {}
a[[1]], a[nil] = 5, 6
p a
b = {}
b[true], b[nil] = 1, 2
p b
