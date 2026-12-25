# rbs_inline: enabled
# spinel: reject-subclass: unsupported equality
# A subclass makes the private to_ary public (CRuby answers true, false).
class A
  def ==(o) = true
  private def to_ary = [1]
end
class B < A
  public :to_ary
end
#: (A) -> bool
def cmp(a) = [1] == a
p cmp(B.new), cmp(A.new)
