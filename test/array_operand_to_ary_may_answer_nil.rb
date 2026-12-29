# An Array operation converts its operand through a to_ary that may answer nil:
# the Array it answers is the operand, and nil is CRuby's TypeError.
class MaybeList
  def initialize(l) = @l = l
  def to_ary = @l
end
some = MaybeList.new([1, 2])
none = MaybeList.new(nil)
p([0] + some)
p([0, 1] - some)
p([2, 3] & some)
p([5] | some)
p([9].concat(some))
begin
  p([0] + none)
rescue TypeError => e
  puts e.message
end
