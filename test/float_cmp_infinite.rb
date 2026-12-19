# An infinite Float's <=> asks its operand #infinite? before #coerce, as
# CRuby's flo_cmp does: an object that says it is infinite with the Float's
# sign compares equal, one of the other sign sits on its side, and a false
# or nil answer puts the object below +Infinity and above -Infinity.
class PosInf
  def infinite?
    1
  end
end
class NegInf
  def infinite?
    -1
  end
end
class Finite
  def infinite?
    nil
  end
end
class Unasked
  def coerce(other)
    [other, 1.0]
  end
end
inf = 1.0 / 0
p(inf <=> PosInf.new)
p(-inf <=> PosInf.new)
p(inf <=> NegInf.new)
p(-inf <=> NegInf.new)
p(inf <=> Finite.new)
p(-inf <=> Finite.new)
p(1.5 <=> Finite.new)
p(inf <=> Unasked.new)
obj = Object.new
def obj.infinite?
  1
end
p(inf <=> obj)
p(-inf <=> obj)
p(inf <=> Object.new)
p((inf <=> PosInf.new) == 0)
class TrueInf
  def infinite?
    true
  end
end
r_true = (inf <=> TrueInf.new rescue $!.class.name); p r_true
class StrInf
  def infinite?
    "1"
  end
end
class FltInf
  def infinite?
    -0.5
  end
end
r_str = (inf <=> StrInf.new rescue $!.class.name); p r_str
p(inf <=> FltInf.new)
p(-inf <=> FltInf.new)
