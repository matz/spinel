# A super that passes a splat, from a method of a Hash or Array subclass with
# its own each, to a method the subclass has from Enumerable: it walks that
# each with the count the run brings. One with no each reads the table.
class Pairs < Hash
  def each
    yield [1, 2]
    yield [3, 4]
    self
  end
  def first(*n) = super
  def take(*n) = super(*n)
  def drop(n, *rest) = super
  def map(*args, &block) = super
  def inject(*args, &block) = super
  def each_slice(*args, &block) = super
  def min_by(*args, &block) = super
  def sort_by(...) = super
  def include?(*args) = super
end
class Items < Array
  def each
    yield 7
    yield 8
    self
  end
  def inject(*args, &block) = super
  def each_slice(*args, &block) = super
  def first(*n) = super
end
class Plain < Hash
  def first(*n) = super
  def map(*args, &block) = super
end

def show(label)
  puts "#{label}: #{yield.inspect}"
rescue => e
  puts "#{label}: #{e.class}: #{e.message}"
end

pairs = Pairs.new
pairs[:real] = 1
pairs[:other] = 2
show("first") { pairs.first }
show("first(1)") { pairs.first(1) }
show("first(1, 2)") { pairs.first(1, 2) }
show("take(1)") { pairs.take(1) }
show("drop(1)") { pairs.drop(1) }
show("map") { pairs.map { |k, v| v } }
show("inject") { pairs.inject { |a, b| a + b } }
show("inject([])") { pairs.inject([]) { |a, b| a + b } }
show("inject([], :+)") { pairs.inject([], :+) }
show("each_slice") { out = []; pairs.each_slice(1) { |s| out << s }; out }
show("min_by") { pairs.min_by { |k, v| -v } }
show("min_by(1)") { pairs.min_by(1) { |k, v| -v } }
show("sort_by") { pairs.sort_by { |k, v| -v } }
show("include?") { [pairs.include?(:real), pairs.include?(1)] }
show("mixed") { [pairs, 1].first.first(1) }

items = Items.new([9, 9])
show("items inject") { items.inject { |a, b| a + b } }
show("items inject(1)") { items.inject(1) { |a, b| a + b } }
show("items each_slice") { out = []; items.each_slice(2) { |s| out << s }; out }
show("items first") { [items.first, items.first(1)] }

plain = Plain.new
plain[:a] = 1
show("plain first") { [plain.first, plain.first(1)] }
show("plain map") { plain.map { |k, v| [v, k] } }
