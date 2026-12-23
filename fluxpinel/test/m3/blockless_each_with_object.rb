# each_with_object with no block answers an Enumerator, whose answer is the object
require "set"
def t; p yield; rescue => e; puts "#{e.class}: #{e.message}"; end

class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each = (@a.each { yield _1 }; self)
  def inspect = "#<Bag>"
end
class Sized < Bag; def size = 7; end
class List < Array; end
Pair = Struct.new(:a, :b)

[[1, 2], {k: 1, l: 2}, (1..3), Pair.new(1, 2), [1, 2].each, [1, 2].map, [1, 2].each_slice(1), [1, 2].enum_for(:each),
 Set[1, 2], Bag.new(1, 2), Sized.new(1, 2), List[1, 2], [], {}, (1...1)].each do |r|
  t { h = {}; [r.each_with_object(h).with_index { |(x, o), i| o[x] = i }.equal?(h), h] }
  t { r.each_with_object([]).with_index(5) { |(x, o), i| o << [x, i] } }
  t { r.each_with_object([]).each_with_index { |(x, o), i| o << i } }
  t { r.each_with_object([]).each { |x, o| o << x } }
  t { r.each_with_object([].freeze).with_index { |(x, o), i| o << x } }
  t { r.each_with_object(0).with_index { |(x, o), i| o + 1 } }
  t { r.each_with_object(+"s").with_index { |(x, o), i| o << x.to_s } }
  t { r.each_with_object([]).with_index { |(x, o), i| next if i == 0; o << x } }
  t { r.each_with_object([]).with_index { |(x, o), i| break :out if i == 1; o << x } }
  t { r.each_with_object([]).with_index.each { |(x, o), i| o << i } }
  t { r.each_with_object([]).each_with_index.with_index { |((x, o), i), j| o << j } }
  t { r.each_with_object({}).size }
  t { r.each_with_object({}).with_index.size }
  t { r.each_with_object({}) }
  t { r.each_with_object({}).with_index }
  t { e = r.each_with_object([]); e.with_index { |(x, o), i| o << x }; e }
  t { e = r.each_with_object(:m); a = (e.next rescue $!.class); b = (e.next rescue $!.class); e.rewind; [a, b, (e.next rescue $!.class)] }
  t { r.each_with_object(:m).to_a }
  t { r.each_with_object }
  t { r.each_with_object(1, 2) }
end
p (1..).each_with_object([]).size
t { (..5).each_with_object([]).size }
t { [1, 2].each.with_index.each_with_object([]).size }
t { [1, 2].cycle.each_with_object([]).size }
t { [1, 2].cycle.each_with_object([]).with_index { |(x, o), i| break o if i == 3; o << x } }

class Noisy; def inspect = (puts "inspected"; "#<Noisy>"); end
e = [1].each_with_object(Noisy.new)
puts "made"
p e

# to_set, Set.new and lazy read the element and the object, as to_a does
[-> { [3, 1].each_with_object([]) }, -> { [3, 1].enum_for(:each_with_object, []) },
 -> { [3, 1].each_with_object([]).with_index }, -> { [3, 1].each_with_object([]).each_with_index },
 -> { [3, 1].each_with_object([]).with_index.with_index(2) }].each do |e|
  t { e.().to_set }
  t { Set.new(e.()) }
  t { e.().lazy.to_a }
  t { e.().lazy.first }
  t { e.().lazy.first(1) }
  t { e.().lazy.find { true } }
  t { e.().lazy.include?(e.().to_a[1]) }
  t { e.().lazy.find_index(e.().to_a[1]) }
  t { e.().lazy.eager.to_a }
  t { e.().lazy.each_slice(1).to_a }
  t { x = e.().lazy; [x.next, x.peek] }
end
[-> { [3, 1].each_with_object([]) }, -> { [3, 1].enum_for(:each_with_object, []) },
 -> { [3, 1].each_with_object([]).with_index }, -> { [3, 1].enum_for(:each_with_object, []).with_index }].each do |e|
  t { x = e.(); [x.next_values, x.peek_values] }
end
def two = (yield 1, 2; yield [3, 4])
t { [enum_for(:two).next_values, enum_for(:two).to_a, enum_for(:two).to_set, Set.new(enum_for(:two))] }
t { [enum_for(:two).lazy.to_a, enum_for(:two).lazy.first] }
p (1..).each_with_object([]).lazy.first(2)

# eager keeps the values of a step apart, and Set reads an Enumerator through
# its each, as CRuby does
def four = (yield 1, 2; yield 3, 4)
p enum_for(:four).lazy.eager.map { |x| x }, enum_for(:four).lazy.eager.to_a, enum_for(:four).lazy.eager.flat_map { |x| [x] }
p [5, 6].each_with_object([]).lazy.eager.map { |x| x }
own = [3, 4].each
def own.to_a = [:own]
p Set.new(own), Set[1].intersect?([1].each_with_object([])), Set[1].disjoint?([1].each_with_object([]))
p Set[[1, 2]].intersect?(enum_for(:four)), Set[[1, 2]].disjoint?(enum_for(:four))
p Set.new([3, 1].enum_for(:find)), [3, 1].enum_for(:find).to_set
