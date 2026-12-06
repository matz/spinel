# A bare `super` hands a parameter that became the general Array (bound
# from an ivar a push through an alias widened) to the parent's method,
# whose parameter takes it as it is: the push stays on the caller's Array
# in every --int-overflow mode, through two levels of bare supers too.
class P
  def keep(a) = (a << 2.0; a.size)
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
  def run(go)
    keep(@buf) if go
    keep([1.0])
  end
end

class G < F
  def keep(a)
    super
    a.size
  end
end

f = F.new
f.foreign(false)
f.run(false)
p G.new.keep([0.5])

class Q
  def tail(n, a) = (a << n; a.size)
end

class R < Q
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str" if use
  end
  def tail(n, a)
    super
    p a
  end
  def run(go)
    tail(3.0, @buf) if go
    tail(5.0, [4.0])
  end
end

r = R.new
r.foreign(false)
r.run(false)
