# A sort comparator a method hands both to a builtin Array and to a
# class's own sort, which calls the block with Integers: the Array's
# elements reach the same block, so a pair of a String and an Integer
# answers nil from `<=>` and sort raises ArgumentError, not a TypeError
# from reading that nil as an Integer.

class Box
  def sort(&blk) = [:box, blk.call(2, 1)]
  def map!(&blk) = [:box, blk.call(3)]
end

def s(v) = v.sort { |a, b| b <=> a }
def m(v) = v.map! { |x| x.to_s }

p s(Box.new)
p s([3, 1, 2])
p s(%w[b a c])
begin
  s([1, "a"])
rescue ArgumentError => e
  p e.class
  puts e.message
end
p m(Box.new)
p m([1, :a, "b"])
