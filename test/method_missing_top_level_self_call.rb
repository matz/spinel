# A top-level method_missing answers a call on self, written or not, in a
# class's method: with arguments, keywords and a block, two in one
# expression, through super and on a maybe-nil receiver's method; the hook
# is a def under a run-time condition, which ran before the calls.
$on = ENV["SPINEL_TEST_UNSET_VARIABLE"].nil?

class B
  def go = bar(1)
  def go2 = self.bar(2)
  def blk = bar(1) { 3 }
  def two = [bar(1), qux(2, k: 3)]
  def maybe(x) = x ? bar(x) : nil
end
class C < B
  def go = super
end
def method_missing(n, *a, **k, &b) = [:top_mm, n, a, k, b&.call] if $on

p B.new.go
p B.new.go2
p B.new.blk
p B.new.two
o = $on ? B.new : nil
p o&.maybe(4)
p B.new.maybe(nil)
p C.new.go
p [B.new, C.new].map(&:go)
