# `alias saved []` ahead of `def []` in a Struct class's singleton class
# body that is itself under a run-time branch: the alias is the
# constructor, as it is in a body no branch holds
Point = Struct.new(:x)
if ARGV.size < 100 then class << Point
  alias saved []
  def [](x) = saved(x + 10)
end end
p Point.saved(3).x
p Point[3].x
