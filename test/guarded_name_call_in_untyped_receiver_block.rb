# A call of a name whose visibility the run edits (`private(n)` by a name the
# run gives), made in a block whose receiver has no one type: the block's
# function reads the caller's class for the check, so it captures self.
class Seg
  def self.hide(n) = private(n)
  def a = 1
  def initialize(v) = @segs = ARGV.empty? ? v : Struct.new(:a).new(1)
  def pre? = @segs.any? { |s| s.is_a?(String) }
  def num = @segs.count { |s| s.is_a?(Integer) }
end
Seg.hide(:a)
p Seg.new([1, "a"]).pre?
p Seg.new([1, 2]).pre?
p Seg.new([1, "a", 2]).num
p((Seg.new([]).a rescue :private))
