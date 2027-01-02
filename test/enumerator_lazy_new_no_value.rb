# Lazy.new: a yield of no value stays one, in and out; a Range subclass walks with its own each
Enumerator::Lazy.new([1]) { |y, _| y.yield }.each { |*v| p v }
Enumerator::Lazy.new([1]) { |y, _| y.yield nil }.each { |*v| p v }

class M
  include Enumerable
  def each
    yield
    yield nil
    yield 1, 2
  end
end
p Enumerator::Lazy.new(M.new) { |y, *v| y << v }.to_a

class R < Range
  def each
    yield 99
  end
end
l = R.new(1, Float::INFINITY).lazy
p l.each { |v| break v }
p l.map { |v| v + 1 }.first(1)

# a source's yield answers nil, whatever the block of Lazy.new does
class S
  include Enumerable
  def each
    r = yield :first
    yield r
  end
end
class S2
  def each
    r = yield :first
    yield r
  end
end
p Enumerator::Lazy.new(S.new) { |y, v| y << v; :block_result }.to_a
p Enumerator::Lazy.new(S2.new) { |y, v| y << v; :block_result }.to_a
