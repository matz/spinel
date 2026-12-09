# `x.class.new` where the program defines its own `class`: the method's
# answer is built, not x's class, so the arms keep every class it may be.
class B
  def initialize(x)
    @x = x
  end
end

class A
  def class
    B
  end
end

def make(a)
  a.class.new(1)
end

p make(A.new).class
