# `case other when K` where other's settled type is never a K: the arm
# leaves the case, as `if other.is_a?(K)`'s does, so its body is not typed
# against a value it never holds (`other.jd` on an Array was refused as an
# unsupported equality). A boxed array is decided too, nil answering the same.
class D
  def initialize(jd) = @jd = jd
  def jd = @jd

  def ===(other)
    case other
    when Numeric
      jd == other.to_i
    when D
      jd == other.jd
    else
      nil
    end
  end

  def kind(other)
    case other
    when D then "d"
    when Array then "array"
    end
  end
end

d = D.new(3)
p(d === [1, 2])
p d.kind([0, "x"])

# A class read before its definition runs is CRuby's NameError: that arm stays.
def early(v)
  case v
  when Later then :matched
  else :miss
  end
rescue NameError => e
  e.class
end
p early([1])

class Later; end
