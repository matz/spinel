# A parameter bound from an ivar widened after the fixpoint that is also stored
# into a global keeps its typed Array, as the global does: made general, it
# would be copied into the global away from the push after.
class F
  def initialize = (@buf = Array.new(2, 0.0))
  def foreign(use)
    @other = use && @buf
    @other << "str" if use
  end
  def keep(a)
    $g = a
    a << 9.5
    a.size
  end
  def run = keep(@buf)
end
f = F.new
f.foreign(false)
$g = [1.0]
p f.run
p $g
