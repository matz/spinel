# A slot bound from an ivar widened after the fixpoint keeps its Array type
# when a value made from its elements is the block value of the program's
# own Enumerator class (`F::Enumerator`, which shadows the core one): its
# `new` runs the program's initialize, which keeps the block's value. The
# core Enumerator's generator throws its block's value away; this one's
# Array went general while `keep`'s parameter stayed typed and took a copy,
# so the `<< 9.0` was lost.
class F
  def initialize
    @buf = Array.new(2, 0.5)
  end
  def foreign(use)
    @other = use && @buf
    @other << "str" if use
  end
  def keep(t) = (t << 9.0; t.size)
  class Enumerator
    attr_reader :row
    def initialize
      @row = yield
    end
  end
  def m(a)
    e = Enumerator.new { [a[0]] }
    keep(e.row)
    p e.row
  end
  def run(go)
    m(@buf) if go
    m([0.5, 2.25])
  end
end

f = F.new
f.foreign(false)
f.run(false)
