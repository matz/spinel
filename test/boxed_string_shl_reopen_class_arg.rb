# Reopened String#<< whose parameter is typed TY_CLASS still dispatches on a
# boxed String receiver.

class String
  def <<(x) = x
end

d = [String.new("seed"), 1][0]
p(d << String)
