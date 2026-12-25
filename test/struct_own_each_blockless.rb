# A Struct's or Data's own each runs when it is called without a block.
def t
  p yield
rescue LocalJumpError => e
  puts "#{e.class}: #{e.message}"
end
Pair = Struct.new(:a) do
  def each
    yield a
    yield a + 1
  end
end
One = Data.define(:a) do
  def each = yield(a)
end
class Twice < Struct.new(:x)
  def each
    return enum_for(:each) unless block_given?
    yield x
    yield x * 2
  end
end
class Below < Twice; end
class Listed < Struct.new(:x)
  def each = [:own, x]
end
module Yields
  def each = yield(1)
end
class Mixed < Struct.new(:a)
  include Yields
end
class Super < Struct.new(:a, :b)
  def each
    super
  end
end
class Either < Struct.new(:a)
  def each
    return to_enum(:each) { 7 } if a > 5 && !block_given?
    super
  end
end
class Plain < Struct.new(:a, :b); end

t { Pair.new(1).each }
t { One.new(1).each }
t { Mixed.new(1).each }
t { Listed.new(3).each }
t { Twice.new(3).each.size }
t { Twice.new(3).each.to_a }
t { Twice.new(3).each.next }
t { Twice.new(3).each.with_index(1).map { |x, i| x * i } }
t { Below.new(4).each.to_a }
t { a = []; Twice.new(3).each { |x| a << x }; a }
t { Plain.new(1, 2).each.size }
t { Plain.new(1, 2).each.to_a }
t { Super.new(1, 2).each.size }
t { Super.new(1, 2).each.to_a }
t { [Either.new(1).each.size, Either.new(9).each.size] }
