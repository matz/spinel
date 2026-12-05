# A call whose receiver may be either of two classes binds its typed local
# into both classes' method of the name, so the one also bound from an ivar
# widened after the fixpoint keeps its typed Array and its dispatch arm.
class A
  def add(a)
    a << 1.5
    a.size
  end
end
class B
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str" if use
  end
  def add(a)
    a << 2.5
    a.size
  end
  def run = add(@buf)
end
b = B.new
b.foreign(false)
b.run
[A.new, B.new].each do |o|
  y = Array.new(1, 0.25)
  o.add(y)
  p y
end
