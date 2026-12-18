# A block with a break handed to a call on a value that is an Array or a
# program object with its own method of the name: the Array's arm answers
# the builtin, the break leaves through the wrapper.
class Box
  def sort(&blk) = blk.call(2, 1)
  def map(&blk) = [:box, blk.call(5)]
  def select(&blk) = :sel
end
def s(v) = v.sort { |a, b| break if a == 99; b <=> a }
p s(Box.new)
p s([3, 1, 2])
def t(v) = v.sort { |a, b| break :stop if a == 2; b <=> a }
p t([1, 3]), t([2, 1])
def m(v) = v.map { |x| break [x, :out] if x == 7; x * 2 }
p m(Box.new), m([1, 2]), m([7, 8])
def f(v) = v.select { |x| break 0 if x > 5; x.odd? }
p f(Box.new), f([1, 2, 3]), f([1, 9])
