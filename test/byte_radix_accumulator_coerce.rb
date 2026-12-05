# A step's operand that is a program object answers `|` through its coerce,
# as on a machine Integer, and a String from the object's own `|` raises
# NoMethodError at the next pass, as CRuby's does
class Ten
  def coerce(other) = [other, 10]
end

class Wrap
  def initialize(v) = @v = v
  def coerce(o) = [Wrap.new(o), self]
  def |(o) = "or:#{o.class}"
end

def grow(b, passes)
  n = 1
  i = 0
  while i < passes
    n = (n << 8) | b
    i += 1
  end
  n
end

p grow([Ten.new, 1][0], 1), grow(Ten.new, 1)
begin
  p grow([Wrap.new(3), 1][0], 9)
rescue NoMethodError => e
  p e.message
end
