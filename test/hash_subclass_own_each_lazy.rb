# lazy on a Hash or Array subclass with its own each reads that each, one
# element at a time, on a receiver of a known class and on one known only at
# run time. A subclass with no each, a Hash and an Array are read as before.
class Pairs < Hash
  def each
    $steps << 1
    yield [1, 2]
    $steps << 2
    yield [3, 4]
    self
  end
end
class Items < Array
  def each
    yield 7
    yield 8
    self
  end
end
class Plain < Hash; end
class Nums
  include Enumerable
  def each
    yield [5, 6]
    self
  end
end

def steps
  $steps = []
  [yield, $steps]
end
def firsts(x) = x.lazy.map { |e| e }.first(1)

pairs = Pairs.new
pairs[:real] = 1
p steps { pairs.lazy.map { |e| e }.first(1) }
p steps { pairs.lazy.select { |k, v| v > 2 }.to_a }
p steps { pairs.lazy.first }
p steps { Pairs.new.lazy.map { |k, v| v }.to_a }
p steps { firsts(pairs) }
held = pairs.lazy
p steps { held.map { |k, v| k }.first(1) }
p pairs.to_a, pairs.map { |e| e }
p Items.new([9]).lazy.map { |e| e + 1 }.first(1)
plain = Plain.new
plain[:a] = 1
p plain.lazy.map { |k, v| [v, k] }.to_a

[pairs, Items.new([9]), plain, Nums.new, { b: 2 }, [[3, 4], [5, 6]], nil, 1].each do |o|
  next if o.is_a?(Integer)
  p steps { o&.lazy&.map { |e| e }&.first(1) }
  next if o.nil?
  p o.lazy.map { |e| e }.to_a, o.lazy.take(1).to_a, o.lazy.drop(1).to_a, o.lazy.reject { |e| e.nil? }.first
end
