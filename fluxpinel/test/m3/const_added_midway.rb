# A target of a multiple assignment can define the first const_added of the
# program, which changes the array: the constants after it take the elements
# that the array had.

class Setter
  def v=(_)
    def Held.const_added(_) = $values.clear
  end
end

module Held; end
$values = [0, 1, [2, 3], 4, 5]
Setter.new.v, Held::A, (Held::B, last), *Held::C = $values
p Held::A, Held::B, last, Held::C, $values
