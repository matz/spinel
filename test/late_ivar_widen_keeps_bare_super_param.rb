# A parameter bound from an ivar widened after the fixpoint keeps its
# Array type when a bare `super` (one in a block too) hands it to the
# parent's method: the parameters go there with no read the pass sees, so
# making them the general Array would pass a general Array where the
# parent's parameter is a typed one (the C did not compile).
class P
  def keep(a) = (a << 2.0; a.size)
  def again(a) = (a << 4.0; a.size)
end

class F < P
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str" if use
  end
  def keep(a)
    super
    p a
  end
  def again(a)
    [1].each { super }
    p a
  end
  def run(go)
    keep(@buf) if go
    keep([1.0])
    again(@buf) if go
    again([3.0])
  end
end

f = F.new
f.foreign(false)
f.run(false)
