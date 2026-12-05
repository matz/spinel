# An ivar set through an attribute writer from an ivar made the general
# Array after the fixpoint takes the general Array too, and so does the
# receiver of the each_with_index read back through the reader.
class Ctx
  attr_accessor :resid
end
class F
  def initialize = (@buf = Array.new(2, 0.0))
  def back(ctx) = (ctx.resid = @buf; ctx.resid.each_with_index { |x, i| p [x, i] })
  def foreign(use)
    @other = use && @buf
    @other << "str"
  end
end
f = F.new
f.foreign(true)
f.back(Ctx.new)
