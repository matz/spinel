# An ivar made the general Array after the fixpoint rebinds the slots bound
# from it where the value of Enumerable's copy is kept: the local that takes
# each_with_index's answer (the receiver), each_with_object's receiver, and
# the local that takes an attribute writer's value
class Ctx
  attr_accessor :resid
end

class F
  def initialize = (@buf = Array.new(2, 0.0); @ibuf = Array.new(2, 0))

  def foreign
    o = ARGV.empty? && @buf
    o << "str"
    q = ARGV.empty? && @ibuf
    q << "s"
  end

  def show
    x = @buf.each_with_index { |v, i| p [v, i] }
    p x
    y = @buf.each_with_object(nil) { |v, m| p v }
    p y
    z = @ibuf.each_with_index { |v, i| p [v, i] }
    p z.size
  end

  def back(ctx)
    w = (ctx.resid = @buf); ctx.resid.each_with_index { |v, i| p [v, i] }
    p w.last
  end
end

f = F.new
f.foreign
f.show
f.back(Ctx.new)
