# Whether the program makes an endless Range is asked of each Range's ends;
# an end computed from a boxed receiver's size, whose own type depends on the
# answer, asks it again

def upto_last(x, flag)
  r = 0..(flag ? x.size - 1 : 5)
  r.to_a
end
p upto_last([1, 2, 3], true)
p upto_last("ab", false)
p upto_last(1..4, true)

def total(x, n) = (0..(n > 1 ? x.size - 1 : x.size + n)).sum
p total([1, 2, 3], 2)
p total({ a: 1 }, 1)
p total(1..4, 2)

def counted(x, flag) = Range.new(0, (flag ? x.count - 1 : 2)).to_a
p counted([4, 5], true)
p counted(1..3, true)
p counted([], false)

class Box
  def initialize(v) = @v = v
  def twice(k) = (0..(k ? @v.size - 1 : 0)).map { |i| i * 2 }
end
p Box.new([1, 2, 3]).twice(true)
p Box.new("abcd").twice(true)
p Box.new(1..4).twice(false)
