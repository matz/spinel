# A #coerce that takes the other operand and optional parameters besides
class C
  def coerce(other, k = 2) = [other, k]
end

class Kw
  def coerce(other, k: 4) = [other, k]
end

class Rest
  def coerce(other, *rest) = [other, rest.size + 10]
end

class Fl
  def coerce(other, f = 0.5, **opts) = [other.to_f, f + opts.size]
end

class D
  attr_reader :v
  def initialize(v) = @v = v
  def coerce(other, k = 0) = [D.new(other + k), self]
  def -(x) = D.new(@v - x.v)
end

p 3 - C.new
p 3.0 * C.new
p 10 + Kw.new
p 1.5 + Kw.new
p 7 - Rest.new
p 2 * Fl.new
p 4.0 / Fl.new
p 3 <=> C.new
p 1 < C.new
p 2.5 >= C.new
x = [C.new, Kw.new][1]
p 6 - x
p 6.0 - x
p (10 - D.new(3)).v
p (2.5 - D.new(1)).v
