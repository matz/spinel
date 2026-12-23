# A walk on a parameter typed only in a later round fills an object Array:
# the block's last statement counts as thrown away there too (no method of
# the program is named times), so the Array is not boxed for a round, and its
# each_with_index with a break stays the inline loop, without the setjmp
# scope of the Enumerable copy.
class Chip
  attr_reader :n

  def initialize(n)
    @n = n
  end
end

def scan(k)
  xs = []
  k.times { |i| xs << Chip.new(i) }
  last = -1
  r = 0
  3.times do
    xs.each_with_index { |c, i| last = i; break if c.n == 5 }
    r += last
  end
  r
end

p scan(8), scan(3)
