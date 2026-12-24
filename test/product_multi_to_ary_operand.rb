class Src
  def initialize(*a); @a = a; end
  def to_ary; @a; end
end
b = [1, 2]
p b.product(Src.new(5, 6), [7])
p b.product(Src.new(5, 6))
