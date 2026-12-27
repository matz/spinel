# A value that may hold a class with its own comparison operator (`def self.<(o)`)
# runs it, beside other classes and values, whose comparison is the builtin one.
class Foo
  def self.<(o) = o > 3
  def self.>=(o) = :ge
end
class Bar < Foo; end
class Pt
  def >=(o) = :pt
end
def g(i) = [Foo, String, Integer, Bar, 5, Pt.new][i]
p(g(0) < 7, g(3) < 2, g(2) < Numeric, g(4) < 9, g(1) < String)
p(g(3) >= 1, g(5) >= 2, g(4) >= 2, g(1) >= String)
begin; p(g(1) < 3); rescue => e; p e.class; end

$n = 0
def side = ($n += 1; 7)
def k(i) = [Foo, String][i]
p(k(0) < side)
begin; p(k(1) < side); rescue => e; p e.class; end
p(k(1) < (side; Object), (Object.new; k(0)) < (Object.new; 9))
p $n
