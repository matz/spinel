# A nil that one yield hands a block parameter and another hands a Symbol, a true or a Range, on a receiver only
# the run knows and on a known one: those have no nil of their own, and the block read the first Symbol or false.
class L
  def s; yield :a, 1; yield nil, 2; end
  def i; yield 5, 1; yield nil, 2; end
  def f; yield 1.5, 1; yield nil, 2; end
  def t; yield "x", 1; yield nil, 2; end
  def b; yield true, 1; yield nil, 2; end
  def a; yield [1], 1; yield nil, 2; end
  def h; yield({a: 1}, 1); yield nil, 2; end
  def r; yield 1..2, 1; yield nil, 2; end
  def k; yield L, 1; yield nil, 2; end
  def n; yield 1, :z; yield 2, nil; end
  def v; x = nil; yield :q, 1; yield x, 2; end
  def w(x); yield :q, 1; yield (x ? nil : :r), 2; end
end
def one(o)
  o.s { |x, y| p [:s, x, y] }
  o.i { |x, y| p [:i, x, y] }
  o.f { |x, y| p [:f, x, y] }
  o.t { |x, y| p [:t, x, y] }
  o.b { |x, y| p [:b, x, y] }
  o.a { |x, y| p [:a, x, y] }
  o.h { |x, y| p [:h, x, y] }
  o.r { |x, y| p [:r, x, y] }
  o.k { |x, y| p [:k, x, y] }
  o.n { |x, y| p [:n, x, y] }
  o.v { |x, y| p [:v, x, y] }
  o.w(1) { |x, y| p [:w, x, y] }
end
one([L.new, 3][ARGV.size])
L.new.b { |x, y| p x }
L.new.r { |x, y| p x }
def h(&b) = L.new.s(&b)
h { |x, y| p x }
q = proc { |x, y| p x }
q.call(:a, 1); q.call(nil, 2); q.call(true, 1)
q2 = proc { |x, y| p x }
q2.call(:a, 1); q2.call(nil, 2)
q3 = proc { |x, y| p x }
q3.call(true, 1); q3.call(nil, 2)
q4 = proc { |x, y| p x }
q4.call(1..2, 1); q4.call(nil, 2)
