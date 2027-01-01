# `super(...)`, and a bare super from a method that takes `...`, into a method of a builtin class or module: each call
# hands on the arguments, the keywords and the block it was given.
class S
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def first(...) = super(...)
  def min(...) = super
  def sum(...) = super(...)
  def map(...)
    r = super(...)
    [r, super]
  end
  def inject(...) = super(...)
  def each_slice(...) = super(...)
end
s = S.new
p s.first, s.first(1), s.min, s.min(1), s.sum, s.sum(1), s.sum { |x| x * 2 }
p s.map { |x| x + 1 }, s.inject(:+), s.inject(2) { |a, b| a * b }, s.each_slice(1).to_a
p [s, [4, 5]].map { |x| x.first }, [s, [4, 5]].map { |x| x.first(1) }

class A < Array
  def first(...) = super(...)
  def push(x, ...)
    super(x, ...)
  end
  def fill(v, ...) = super(v, ...)
  def join(...) = super
  def [](...) = super(...)
end
a = A.new
a.push(1, 2)
a.push(3)
p a.first, a.first(2), a[0], a[1, 2], a.join, a.join("-"), a.fill(0, 1), a.fill(7)

class H < Hash
  def fetch(...) = super(...)
  def merge(...) = super(...)
end
h = H.new
h[:a] = 1
p h.fetch(:a), h.fetch(:b, 2), h.fetch(:b) { 3 }, h.merge({ b: 2 }), h.merge({ a: 2 }) { |_, x, y| x + y }

class T < String
  def index(...) = super(...)
  def sub(...) = super(...)
  def split(...) = super
  def lines(...) = super(...)
  def concat(...) = super(...)
end
t = T.new("a-b-c")
t.concat
t.concat("\n", "d")
p t, t.index("b"), t.index("-", 2), t.sub("a", "z"), t.sub("a") { |x| x.upcase }, t.split("-"), t.split("-", 2)
p t.lines, t.lines(chomp: true)

# from a module, which one class includes and another prepends
module Log
  def fetch(...)
    puts "fetch"
    super(...)
  end
end
class LA < Array
  prepend Log
end
class LH < Hash
  include Log
end
la = LA.new([1])
p la.fetch(0), la.fetch(9, 1), la.fetch(9) { |i| i }
lh = LH.new
lh[:a] = 1
p lh.fetch(:a), lh.fetch(:b, 2)
