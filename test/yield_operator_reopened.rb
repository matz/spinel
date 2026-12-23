# An operator the program reopened, on a block's value: it answers its
# method's value at that site, and the builtin's at a site of another kind.
class Float
  def -(other) = 42
end

class Complex
  def *(other) = "times"
end

def less(x) = yield(x) - 1.5
p less(1) { |x| x + 0.5 }
p less(2) { |x| x * 2r }

def short(x) = 1.5 - yield(x)
p short(1) { |x| x }
p short(1) { |x| x + 0.5 }

def doubled(x) = yield(x) * 2
p doubled(1) { |x| Complex(x, 2) }
p doubled(2) { |x| x }
