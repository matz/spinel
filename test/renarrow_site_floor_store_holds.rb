# An alias group's site floor set by a store of a value that is boxed for
# good (`v` is a Float or a String) keeps its kind: the re-narrow resets the
# floor while `v` is a reset local, then takes it back once `v` comes out
# boxed again. Before that, `@resid`, handed the site's Array through an
# attr_accessor, ended a boxed value rather than the general Array.
class Ctx
  attr_accessor :resid
  def initialize = (@resid = nil)
end

class Forest
  def initialize(flag)
    @flag = flag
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
    res_p.each_with_index { |x, i| p [x, i] }
    res_p.size
  end
end

p Forest.new(false).backfit(Ctx.new)
p Forest.new(true).backfit(Ctx.new)
