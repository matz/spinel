# A `new` called inside the program's own `self.new` calls that `self.new`
# again, as any other method calling itself does: bare or on self, in the
# body or in a block, on a module or a class. It does not build an instance.
module Tree
  def self.new(input, op)
    return input unless input.is_a?(Array)
    input.map { |i| new(i, op) }.inject(op)
  end
end
p Tree.new([1, [2, 3]], :+)

module Flat
  def self.new(x)
    return x unless x.is_a?(Array)
    x.map { |i| self.new(i) }
  end
end
p Flat.new([1, [2]])

class Pair
  def self.new(x)
    return x unless x.is_a?(Array)
    [new(x[0]), new(x[1])]
  end
end
p Pair.new([1, [2, 3]])

class Countdown
  def self.new(n)
    n > 0 ? new(n - 1) : :done
  end
end
p Countdown.new(2)
