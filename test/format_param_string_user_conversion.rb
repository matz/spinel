# A format String or an Integer in a parameter: `%` of either, and fdiv beside it.
class Real
  def to_f = 2.5
end
class Whole
  def to_i = 7
end

def remainder(x, y) = x % y
p remainder("%08.3f|", Real.new), remainder(17, 5)
p remainder("%d %s", [Whole.new, :a])
p 7.fdiv(2)
