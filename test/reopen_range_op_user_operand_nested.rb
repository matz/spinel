# A reopened Range#+ or Range#- that calls the operator again on a boxed
# Range with a program object as the operand: the reopened method answers,
# also from inside its own body.
class Operand; end
class Range
  def +(o)
    return 42 if o.is_a?(Operand)
    [("b".."b"), 0][0] + Operand.new
  end
  def -(o)
    return 43 if o.is_a?(Operand)
    [("b".."b"), 0][0] - Operand.new
  end
end
r = [("a".."a"), 0][0]
p r + 1, r - 1
p r + Operand.new, r - Operand.new
p [(1..2), 0][0] + Operand.new
