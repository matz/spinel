# rbs_inline: enabled
# The operand's class has no to_ary, or a private one, and a class below it decides; a <=> that yields is asked too.
class A
  def ==(o) = true
end
class B < A
  def to_ary = [1]
end
#: (A) -> bool
def cmp(a) = [1] == a
p cmp(B.new), cmp(A.new)
class Priv
  def ==(o) = true
  private def to_ary = [1]
end
class Sub < Priv
end
#: (Priv) -> bool
def cmp2(a) = [1] == a
p cmp2(Sub.new), cmp2(Priv.new)
class Cmp
  include Comparable
  def to_ary = [1]
  def <=>(o)
    return yield(o) if o == [9]
    puts "asked"
    0
  end
end
p [1] == Cmp.new
x = [Cmp.new, 1][0]
p [1] == x
