# spinel: share
# Aliasing == to another method later on a Struct or Data subclass (beside
# Object#==) must keep Struct#== / Data#== working before the alias instead of
# looking up the aliased target name as super.

class Object
  def ==(o) = o.equal?(9)
end

class Row < Struct.new(:v)
  def like(o) = o.equal?(3)
end

class Pt < Data.define(:v)
  def same_as(o) = o.equal?(4)
end

def check_row(r) = [r == Row.new(1), r == Row.new(2), r == 3, r == 9, r != 3]
def check_pt(q) = [q == Pt.new(v: 1), q == Pt.new(v: 2), q == 4, q == 9, q != 4]

r1 = Row.new(1)
p1 = Pt.new(v: 1)
nr = ARGV.empty? ? nil : Row.new(1)
np = ARGV.empty? ? nil : Pt.new(v: 1)

p check_row(r1)
p check_pt(p1)
p [nr == 9, nr == nil, np == 9, np == nil]

class Row
  alias == like
end
class Pt
  alias_method :==, :same_as
end

p check_row(r1)
p check_pt(p1)
p [nr == 9, nr == nil, np == 9, np == nil]
