# A splat ahead of an argument that changes the splatted Array passes the
# elements the Array held where the splat stands, as CRuby 4.0 reads them
# in a call with keywords and a second splat. A call with one splat and
# keywords reads the splat after the positionals that follow it, as CRuby
# 4.0 does.
class Target
  def gsub(*a, **kw) = [a, kw]
  def m(*a, **kw, &b) = [a, kw, b ? b.call : nil]
end

class Wrap
  def initialize = @t = Target.new
  def gsub(*a, **) = @t.gsub(*a, a.pop, *a, **)
  def named(*a, **kw) = @t.gsub(*a, a.pop, *a, **kw)
  def other(*a, **) = @t.m(*a, a.pop, *a, **)
  def other_named(*a, **kw) = @t.m(*a, a.pop, *a, **kw)
  def no_kw(*a) = @t.m(*a, a.pop)
  def through_alias(*a, **kw)
    b = a
    @t.m(*a, b.pop, *a, **kw)
  end
  def with_block(*a, **kw, &blk) = @t.m(*a, a.shift, *a, **kw, &blk)
  def one_splat(*a, **kw) = @t.m(*a, a.pop, **kw)
  def one_splat_pair(*a) = @t.m(*a, a.pop, k: 1)
end

w = Wrap.new
p w.gsub(1, 2)
p w.gsub(1, 2, x: 3)
p w.named(1, 2)
p w.named(1, 2, x: 3)
p w.other(1, 2)
p w.other_named(1, 2, x: 3)
p w.no_kw(1, 2)
p w.through_alias(1, 2)
p w.with_block(1, 2) { :blk }
p w.one_splat(1, 2)
p w.one_splat(1, 2, x: 3)
p w.one_splat_pair(1, 2)
