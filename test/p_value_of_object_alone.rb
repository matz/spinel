# The value of `p obj` in a program with no other boxed value: the C had a
# class check that was defined nowhere.
class C
  def inspect = "a\0b"
end
x = (p C.new)
y = (pp x)
puts x.equal?(y)
