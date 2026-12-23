require "stringio"
# a copy made by the parent's methods is of the child's size, with the child's variables
module Me
  def md = dup
  def mc = clone
end
class P < StringIO
  include Me
  def me = dup
  def cl = clone
  def cf = clone(freeze: true)
  def sup = dup_by_super
  def dup_by_super = self.dup
end
class S < P; attr_accessor :own, :a, :b, :c; end
class Sup < StringIO
  def dup = super
  def clone = super
  def me = dup
end
class Kid < Sup; attr_accessor :own, :a, :b, :c; end
def fill(x, i) = (x.own = [i]; x.a = "x" * 5; x.b = i; x.c = 1.5; x)
def show(x) = p(x.class, x.own, x.a, x.b, x.c, x.frozen?)
s = fill(S.new(+"def"), 2)
[s.me, s.cl, s.cf, s.md, s.mc, s.sup].each { show(_1) }
k = fill(Kid.new(+"kid"), 3)
[k.me, k.dup, k.clone].each { show(_1) }
x = s.me
x.own = [4]; x.a = "yy"; x.b = 5; x.c = 2.5
show(x)
show(s)
kept = []
300.times { |i| kept << fill(s.me, i) << fill(s.cl, i) << fill(Kid.new(+"k").me, i) }
p kept.size, kept.sum { _1.b }, kept.map(&:own).flatten.sum
show(x)
p [StringIO.new(+"a"), s].map { _1.dup.class }
def d(v) = v.dup
d(StringIO.new(+"a"))
show(d(s))
