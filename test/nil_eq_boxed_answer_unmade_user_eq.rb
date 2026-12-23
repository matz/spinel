# `x == nil` on a boxed local, beside a class that defines == and is never
# made: the builtin test, its answer where a boxed value is read.
x = false
p x == nil
p x != nil
p nil == x
r = (x == nil)
p r
x = (sq = [false]; _, st = *sq; st)
p x == nil
class NilSymbolSlot
  def ==(emi_0)
  end
end
