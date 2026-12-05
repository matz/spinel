# A slot bound from an ivar widened after the fixpoint keeps its Array type
# when a value read off its elements builds another Array, or reaches an
# ivar that does: made the general Array, the slot's elements read boxed,
# so `[a[0]]`, `[e]` and `@total += e` take the general kind later while
# the parameters already bound from them stay typed and take a copy (each
# `<< 9.0` was lost). Printing an element, a literal of them, or a String
# of them changes no slot (late_ivar_widen_rebinds_enum_self).
class F
  def initialize
    @buf = Array.new(2, 0.5)
    @total = 0.0
  end
  def foreign(use)
    @other = use && @buf
    @other << "str" if use
  end
  def keep(t) = (t << 9.0; t.size)
  def stats(a)
    loc = [a[0]]
    keep(loc)
    p loc
  end
  def each_loc(a)
    a.each { |e| loc = [e]; keep(loc); p loc }
  end
  def visit(a)
    a << 1.5
    a.each { |e| yield e }
    a.size
  end
  def run(go)
    stats(@buf) if go
    stats([0.5, 2.25])
    each_loc(@buf) if go
    each_loc([0.75])
    visit(@buf) { |e| p e } if go
    visit([3.0]) { |e| @total += e }
    loc = [@total]
    keep(loc)
    p loc
  end
end

f = F.new
f.foreign(false)
f.run(false)
