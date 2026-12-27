# super in a class's own method of a name Enumerable has reaches Enumerable's,
# past Kernel's function of the name (select) and a superclass's method.
class Bag
  include Enumerable
  def initialize(a = [3, 1, 2]) = @a = a
  def each(&b)
    @a.each(&b)
    self
  end
  def inspect = "#{self.class}#{@a}"
  def select(&b) = self.class.new(super)
  def zip(*a, &b) = super
  def chain(*a) = super
  def slice_after(*a, &b) = super
  def detect(*a, &b) = super
  def find(*a, &b) = super
  def entries(*a) = super
  def to_set(*a, &b) = super
  def each_entry(*a, &b) = super
  def each_with_index(*a, &b) = super
  def reverse_each(*a, &b) = super
  def each_cons(n, &b) = super
  def each_slice(*a, &b) = super
end

b = Bag.new
p b.select(&:odd?), b.select { |x| x > 1 }
p b.zip([4, 5, 6]), b.zip([4, 5], [7]), b.zip
b.zip([4, 5, 6]) { |x, y| print x * y, " " }
puts
p b.chain([7]).to_a, b.chain.to_a, b.chain([7], [8]).to_a
p b.slice_after(1).to_a, b.slice_after(&:odd?).to_a, b.slice_after { |x| x == 3 }.to_a
begin
  b.slice_after
rescue ArgumentError => e
  puts e.message
end
p b.detect(&:even?), b.find { |x| x < 3 }
p b.entries, b.to_set.size
p b.each_entry.to_a, b.each_entry { |x| print x }.equal?(b)
p b.each_with_index.to_a, b.each_with_index { |x, i| print x * i }.equal?(b)
p b.reverse_each.to_a, b.reverse_each { |x| print x }.equal?(b)
p b.each_cons(2).to_a, b.each_cons(2) { |x| print x.sum }.equal?(b)
p b.each_slice(2).to_a, b.each_slice(2) { |x| print x.sum }.equal?(b)
p b.each_cons(2).map(&:first)

# in a subclass of the class that includes it
class Sub < Bag
  def map(&b) = super.reverse
  def select(&b) = super
  def include?(x) = x.is_a?(Integer) && super
  def count(*a, &b) = super + 100
end
s = Sub.new
p s.map { |x| x * 2 }, s.select(&:odd?), s.include?(1), s.include?("1"), s.count, s.count(1)

# Enumerable stands ahead of the superclass's own methods
class Base
  def map = :base
  def first(*) = :base
  def zip(*) = :base
end
class Under < Base
  include Enumerable
  def each
    yield 3
    yield 1
  end
  def map(&b) = super
  def first(*n) = super
  def zip(*o) = super
end
u = Under.new
p u.map { |x| x + 1 }, u.first, u.first(1), u.zip([1, 2])

# only a blockless call, whose super answers an Enumerator
class Pairs
  include Enumerable
  def each
    yield 3
    yield 1
    yield 2
  end
  def each_cons(n, &b) = super
end
p Pairs.new.each_cons(2).to_a
