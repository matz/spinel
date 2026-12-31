class SmallRow
  attr_reader :value
  def initialize(n)
    @value = n
  end
end

class LargeRow
  def initialize(n)
    @a = n
    @b = n + 1
    @c = n + 2
    @d = n + 3
    @e = n + 4
  end

  def value
    @a + @b + @c + @d + @e
  end
end

def rows(size)
  small = []
  large = []
  size.times do |i|
    small << SmallRow.new(i)
    large << LargeRow.new(i)
  end
  [small.last.value, large.last.value]
end

kept = LargeRow.new(8)
3.times do
  p rows(1800)
  2.times { GC.start }
  p kept.value
end
