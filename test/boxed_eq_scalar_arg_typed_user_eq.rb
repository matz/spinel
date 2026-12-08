# == and != on a boxed receiver with a scalar argument reach a program's ==
# whose parameter another call typed; eql? does not ask a program's ==.
class Leaf
  def ==(other) = true
  alias eql? ==
end

class Plain
  def ==(other) = other == 5
end

p Leaf.new == Leaf.new, Plain.new == Plain.new
[Leaf.new, Plain.new, 1, "s", nil, :y, 2.5].each do |x|
  p [x == 5, x != 5, x == "s", x != nil, x.eql?(5), x.eql?(Leaf.new), x == Leaf.new, x != Plain.new]
end
