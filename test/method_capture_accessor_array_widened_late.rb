# A Method captured on an Array an accessor hands back, which a String store
# elsewhere widens past its Float elements, walks the widened Array: the
# Ruby-written each_with_index takes it as the capture's receiver does.
class Ctx
  attr_accessor :resid
end
class Forest
  def initialize(flag)
    @buf = Array.new(2, 0.0)
  end
  def backfit(ctx)
    walk
    ctx.resid = @buf
    leaf(ctx)
  end
  def walk
    pr = @buf
    v = @flag ? 1.5 : "s"
    pr[0] = v
  end
  def leaf(ctx)
    res_p = ctx.resid
    res_p.method(:each_with_index).call { |x, i| p [x, i] }
  end
end
Forest.new(false).backfit(Ctx.new)
