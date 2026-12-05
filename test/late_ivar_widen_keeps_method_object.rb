# An attribute's ivar bound from an ivar widened after the fixpoint keeps
# its Array type when a Method object of its reader hands the Array to a
# typed parameter: `f.method(:k)` is rewritten to name a wrapper the
# compiler makes (`__bam_<n>`), which only the Method's call reaches, so
# making @k the general Array would copy it away from the parameter and
# lose the push.
class F
  attr_reader :k
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str" if use
  end
  def keep(a)
    @k = a
    a.size
  end
  def run
    keep(@buf)
    0
  end
  def show = p(@k)
end

class G
  def consume(x)
    x << 3.0
    x.size
  end
end

f = F.new
f.foreign(false)
f.run
g = G.new
t = Array.new(1, 5.0)
g.consume(t)
g.consume(f.method(:k).())
g.consume(f.public_method(:k).call)
f.show
p t
