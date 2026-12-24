class Object; def dual3 = "obj"; end
module Comparable
  def dual3 = "cmp"
end
puts 3.dual3, Rational(1, 2).dual3, Time.at(0).dual3
