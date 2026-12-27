# rbs_inline: enabled
class A
  def to_ary = [1]
  def ==(o) = false
end
class B < A
  def ==(o) = o.size == 1
end
class Unused < A
  private :to_ary
end
#: (A) -> bool
def cmp(a) = [1] == a
p cmp(A.new), cmp(B.new)
# Array#== asks only whether the operand has a to_ary, not how it is called.
class Needs
  def to_ary(x) = [x]
  def ==(o) = o == [1]
end
p [1] == Needs.new, [2] == Needs.new
