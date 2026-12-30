class Ordered
  def initialize(i)
    @i = i
  end

  def <=>(other)
    p @i
    0
  end
end

a = [Ordered.new(1), Ordered.new(2)]
a.min
a.max
a.each.min
a.each.max
[Ordered.new(3), Ordered.new(4)].min
[Ordered.new(3), Ordered.new(4)].max

class Same
  def ==(other) = true
end

p [Same.new, Same.new].sort.size
p [{a: 1}, {a: 1}].max

class Unordered
  def <=>(other)
    $asked += 1
    nil
  end
end

$asked = 0
x = Unordered.new
begin
  [x, x].min
rescue ArgumentError => e
  p e.class, $asked
end
