# An operand of zip whose each yields nothing is its to_ary's Array.
class D
  def to_ary = [9]
  def each = 5
end
p [0].zip(D.new)
p [0, 1].zip(D.new, [2])
