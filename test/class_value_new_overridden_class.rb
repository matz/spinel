# `x.class.new` where the program defines its own `class`: on x's class the
# method's answer is built, not x's class, so the arms keep every class it may
# be; a class whose chain defines none keeps the bound of its own `class`
# (`self.class.new` in A builds A or A2, whatever C defines).
class B
  def initialize(x)
    @x = x
  end
end

class A
  def initialize(v)
    @v = v
  end

  def copy
    self.class.new(7)
  end
end

class A2 < A
end

class C
  def class
    B
  end
end

def make(o)
  o.class.new(1)
end

p make(C.new).class
p A.new(1).copy.class
p A2.new(2).copy.class
