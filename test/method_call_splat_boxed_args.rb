# Arguments a Method read out of a container receives through a splat. The
# binding of such a call typed the captured methods' parameters from the
# arguments as written and skipped a splat, so a parameter a direct call
# typed Float kept its Float slot, and the Integers `call(*args)` handed it
# arrived converted to Floats.
class Dispatch
  def initialize
    @table = { "half" => method(:half), "pair" => method(:pair) }
  end
  def invoke(name, *args) = @table.fetch(name).call(*args)
  def lead(name, *rest) = @table[name].call(1, *rest)
  def half(a, b) = [a.class, a / 2, b]
  def pair(a, b) = [a.class, b.class, b / 2]
end

d = Dispatch.new
p d.method(:half).call(1.0, 2.0)
p d.method(:pair).call(1.0, 2.0)
p d.invoke("half", 3, 4)
p d.invoke("half", 3.0, 4)
p d.invoke("pair", 5, 7)
p d.lead("pair", 7)
p d.lead("pair", 7.0)
