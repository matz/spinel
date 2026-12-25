# A version of a method under a run-time condition that takes its block as
# `&b` and calls it, overridden in a subclass by a version that yields:
# called with a block each runs it, and called with none, b is nil, so
# `b.call` raises NoMethodError, as `nil.call` does.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?

class Yl
  def each_val(&b) = b.call(1) if $on
  def total = each_val { |x| x + 1 }
  def via(pr) = each_val(&pr)
end
class YlF < Yl
  def each_val = yield(0.5)
end

p [Yl.new, YlF.new].map(&:total)
p [Yl.new, YlF.new].map { |o| o.via(proc { |x| x * 3 }) }
begin
  Yl.new.each_val
rescue NoMethodError => e
  p [e.class, e.name]
end
