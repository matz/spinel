# rbs_inline: enabled
class A
  def to_ary = [1]
  def ==(o) = true
end
class B < A
  private :to_ary
end
#: (A) -> bool
def cmp(a) = [1] == a
p cmp(A.new), cmp(B.new)
