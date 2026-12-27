# The uses of a Range whose ends are parameters: an index, a clamp, a when, a for, a splat, an Enumerable walk
def slice(a, i, j) = a[i..j]
p slice([1, 2, 3], 0, 1), slice("hello", 1, 3)
def cl(x, a, b) = x.clamp(a..b)
p cl(5, 1, 3), cl("m", "a", "c"), cl(2.5, 1.0, 2.0)
def wh(x, a, b)
  case x
  when a..b then :in
  else :out
  end
end
p wh(2, 1, 3), wh("b", "a", "c"), wh(5, 1, 3)
def f(a, b)
  for i in a..b do p i end
end
f(1, 2)
f("x", "z")
def rnd(a, b) = rand(a..b).between?(a, b)
p rnd(1, 3), rnd(1.0, 2.0)
def ary(a, b) = [*a..b]
p ary(1, 3), ary("a", "c")
def fl(a, x, y) = a.fill(0, x..y)
p fl([1, 2, 3], 1, 2)
def sl(s, x, y) = s.slice!(x..y)
p sl(+"hello", 1, 2), sl([1, 2, 3, 4], 0, 1)
def vals(a, x, y) = a.values_at(x..y)
p vals([1, 2, 3], 0, 1)
def lz(a, b) = (a..b).lazy.map { |x| x }.first(2)
p lz(1, 5), lz("a", "e")
def bs(a, b) = (a..b).bsearch { |x| x >= 3 }
p bs(1, 9)
def su(a, b) = (a..b).sum
p su(1, 9)
def es(a, b) = (a..b).each_slice(2).to_a
p es(1, 3), es("a", "c")
def st(a, b) = (a..b).step(2) { |x| p x }
st(1, 5)
def pc(a, b) = ((a..b) % 2).to_a
p pc(1, 5)
def inj(a, b) = (a..b).inject { |x, y| x + y }
p inj(1, 4), inj("a", "c")
