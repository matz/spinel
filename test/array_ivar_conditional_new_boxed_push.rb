class Ctx
  attr_accessor :resid
end
class Forest
  def initialize(m)
    @buf = m > 5 ? Array.new(3, 0.0) : Array.new(2, 0.0)
  end
  def backfit(ctx)
    ctx.resid = @buf
    leaf(ctx)
    @buf = "x" if ARGV.size > 99
    0
  end
  def foreign
    @other = @buf
    @other << "str"
  end
  def leaf(ctx)
    res_p = ctx.resid
    res_p.each_with_index { |x, i| p [x, i] }
  end
end
f = Forest.new(2)
f.foreign
f.backfit(Ctx.new)
