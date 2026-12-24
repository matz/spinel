module Comparable
  def dual5 = "cmp"
end
class Object; def dual5 = "obj"; end
p Complex(1, 2).dual5
