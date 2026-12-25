# An object made before its class has an each: the builtin iterators raise
# until the first each is defined, and then run the one that stands.
class Bag
  include Enumerable
end
b = Bag.new
def t
  p yield
rescue NoMethodError => ex
  puts ex.message
end
go = lambda do
  t { b.map { |x| x + 1 } }
  t { b.select { |x| x > 1 } }
  t { b.first }
  t { b.include?(2) }
  t { b.sum }
  t { b.each_slice(2).to_a }
  t { b.to_enum.next }
  t { b.lazy.map { |x| x * 2 }.to_a }
  t { b.sort_by { |x| -x } }
end
go.call
class Bag
  def each
    yield 1
    yield 2
  end
end
go.call
class Bag
  def each
    yield 3
  end
end
go.call
