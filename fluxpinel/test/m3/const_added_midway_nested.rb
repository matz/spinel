# A nested target calls to_ary, which can define the first const_added of the
# program and change the array around it.

module Held; end
$values = nil

class Pair
  def to_ary
    def Held.const_added(_) = $values.clear
    [2, 3]
  end
end

$values = [1, Pair.new, 4]
Held::A, (Held::B, inner), Held::C = $values
p Held::A, Held::B, inner, Held::C, $values
