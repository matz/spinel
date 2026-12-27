# The class with the #each may stand below others, or mix it in; reflection does not list the method; open ends
class Range
  def second = first(2).last
end
module Walk
  def each
    yield :m
    yield :n
  end
end
class Base < Range; end
class Mid < Base
  include Walk
end
class Low < Base
  def each
    yield 1, 2
    yield 3
  end
end
class Plain < Range; end
p Mid.new("a", "b").reverse_each.to_a
p Low.new("a", "b").reverse_each.to_a
Low.new("a", "b").reverse_each { |x, y| p [x, y] }
p Plain.new("a", "c").reverse_each.to_a
p Plain.new(1, 3).reverse_each.to_a
p Plain.new("a", "c").reverse_each { |x| print x }
p Base.new("a", "c").reverse_each.first
p (1..3).second
def t
  yield
rescue StandardError => e
  puts "#{e.class} #{e.message}"
end
t { p Low.new(1.0, 2.0).reverse_each.to_a }
t { p Low.new(1.0, 2.0).reverse_each.size }
t { p Low.new(1, 3.5).reverse_each.size }
t { p Low.new(1, 3.5).reverse_each.to_a }
t { p Plain.new(1.0, 2.0).reverse_each.to_a }
t { p Low.new(1, nil).reverse_each.to_a }
t { p Low.new("a", nil).reverse_each.to_a }
t { p Low.new("a", nil).reverse_each.size }
t { p Low.new(nil, "b").reverse_each.to_a }
t { p Low.new(nil, "b").reverse_each.size }
t { p Low.new(nil, 5).reverse_each.take(2) }
t { p Low.new(nil, 5).reverse_each.size }
t { p Low.new(nil, nil).reverse_each { } }
t { Low.new(nil, 5, true).reverse_each { |x| p x; break if x < 3 } }
t { p Low.new(1, 3, true).reverse_each.to_a }
t { p(Low.new("a", "c").reverse_each { |x| break x }) }
class Refl < Range
  def each
    yield 7
    yield 8
  end
end
r = Refl.new("a", "c")
p Refl.instance_methods(false)
p Refl.method_defined?(:reverse_each, false), Refl.method_defined?(:reverse_each)
p r.respond_to?(:reverse_each)
p r.method(:reverse_each).owner
p Refl.instance_method(:reverse_each).owner
p r.send(:reverse_each).to_a
p [r].map(&:reverse_each).map(&:to_a)
p r.method(:reverse_each).call.to_a
p r.method(:reverse_each).arity, r.method(:reverse_each).parameters
