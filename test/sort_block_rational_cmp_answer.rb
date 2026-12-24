class VR
  attr_reader :n
  def initialize(n) = (@n = n)
  def <=>(o) = Rational(@n - o.n, 3)
  def inspect = "VR#{@n}"
end
a = [VR.new(3), VR.new(1), VR.new(2)]
p a.sort { |x, y| x <=> y }
p a.min { |x, y| x <=> y }
p a.minmax { |x, y| x <=> y }
p a.max(2) { |x, y| x <=> y }
