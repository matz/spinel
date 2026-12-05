# An ivar made the general Array after the fixpoint (an alias written
# through `use && @buf` pushes a String) rebinds the slots bound from it
# while it was an Array[Float]: Enumerable's per-site copy of
# each_with_index took its receiver as one, and the String the alias
# pushed raised TypeError there.
class F
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str"
  end
  def show = @buf.each_with_index { |x, i| p [x, i] }
end
f = F.new
f.foreign(true)
f.show
