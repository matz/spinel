# Differing counts, with a block, into Array#tally: refused.
# spinel: reject-unsupported: `...` forwarded into a builtin method, from calls that do not all pass the same number
class K
  def initialize(v) = @v = v
  def tally(...) = @v.tally(...)
end
k = K.new([1, 1, 2])
p k.tally { |x| x }
begin; p k.tally(1) { |x| x }; rescue TypeError => e; p e.class; end
