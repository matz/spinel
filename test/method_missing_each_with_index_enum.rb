# each_with_index forwarded by a method_missing with no block: the Enumerator
# walked the elements, not the [element, index] pairs.
class Own
  extend Enumerable
  def self.each
    yield 7
  end
end
p Own.map { |x| x }
VALUES = [[3, 4], { a: 1 }, 1..2, [3, 4].each]
class Fwd
  def initialize(t) = @t = t
  def method_missing(m, *a, &b) = @t.__send__(m, *a, &b)
  def respond_to_missing?(m, p = false) = true
end
VALUES.each { |v| p Fwd.new(v).each_with_index.to_a }
VALUES.each { |v| p Fwd.new(v).each_with_index.map { |x, i| i } }
VALUES.each { |v| Fwd.new(v).each_with_index { |x, i| p [x, i] } }
VALUES.each { |v| p Fwd.new(v).each_with_index.size, Fwd.new(v).each_with_index.next, Fwd.new(v).each_with_index }
VALUES.each { |v| p Fwd.new(v).each_with_index.with_index(1).to_a }
