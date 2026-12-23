# Range#cover?(range) over a program's own objects: an argument that excludes an
# end past the receiver's is covered when its greatest member is, and an open
# excluded end covers only another excluded one.
class C
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = o.is_a?(C) ? @v <=> o.v : nil
  def succ = C.new(@v + 1)
end
class N
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = @v <=> o.v
end
def c(v) = C.new(v)
def n(v) = N.new(v)
r = c(0)..c(10)
p r.cover?(c(4)...c(11)), r.cover?(c(4)...c(12)), r.cover?(c(4)..c(10)), r.cover?(c(4)..c(11))
p r.cover?(c(4)...c(10)), r.cover?(c(4)...c(4)), r.cover?(c(-1)...c(11)), r.cover?(c(5)..c(4))
x = c(0)...c(10)
p x.cover?(c(4)...c(10)), x.cover?(c(4)..c(10)), x.cover?(c(4)..c(9)), x.cover?(c(4)...c(11))
b = nil..c(10)
p b.cover?(c(4)...c(11)), b.cover?(nil..c(10)), b.cover?(nil...c(10))
p((b.cover?(nil...c(11)) rescue [$!.class, $!.message]))
e = c(0)..nil
f = c(0)...nil
p e.cover?(c(1)..nil), e.cover?(c(1)...nil), f.cover?(c(1)..nil), f.cover?(c(1)...nil), f.cover?(c(1)..c(3))
# no succ: the greatest member of an exclusive Range is unknown
m = n(0)..n(10)
p m.cover?(n(4)...n(11)), m.cover?(n(4)...n(10)), m.cover?(n(4)..n(10))
v = [r, 1][ARGV.size]
p v.cover?(c(4)...c(11))
