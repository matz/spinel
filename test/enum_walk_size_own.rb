# The Enumerator of a blockless walk has the size of the object it walks, asked when it is read: Range's for a subclass
# of Range with an each of its own, the class's own size for another Enumerable, and not the count of what each yields.
class Two < Range
  def each
    yield 10
    yield 20
  end
end
class Nine < Range
  def each
    yield 10
    yield 20
  end
  def size = 9
end
class Bag
  include Enumerable
  def initialize(n) = @n = n
  attr_accessor :n
  def each
    yield 10
    yield 20
  end
  def size = @n
end
class Bare
  include Enumerable
  def each
    yield 10
    yield 20
  end
end

def show(name, e)
  puts "#{name} #{e.size.inspect} #{e.to_a.inspect}"
end

def typed_range(o)
  show "map", o.map
  show "select", o.select
  show "reject", o.reject
  show "flat_map", o.flat_map
  show "each_with_index", o.each_with_index
  show "each_entry", o.each_entry
  show "group_by", o.group_by
  show "partition", o.partition
  show "sort_by", o.sort_by
  show "min_by", o.min_by
  show "filter_map", o.filter_map
  show "find", o.find
  show "take_while", o.take_while
  show "each_slice", o.each_slice(2)
  show "each_cons", o.each_cons(2)
  show "each_with_object", o.each_with_object(0)
  show "map.with_index", o.map.with_index
end

puts "-- a Range subclass"
typed_range(Two.new(1, 5))
puts "-- ... with a size of its own"
n = Nine.new(1, 5)
show "map", n.map
show "flat_map", n.flat_map
show "each_slice", n.each_slice(2)
show "reverse_each", n.reverse_each
puts "-- an Enumerable with a size"
b = Bag.new(7)
show "map", b.map
show "flat_map", b.flat_map
show "find", b.find
show "each_slice", b.each_slice(2)

puts "-- boxed"
[Two.new(1, 5), Nine.new(1, 5), Bag.new(7), Bare.new, (1..3), [4, 5], Two.new("a", "c"), Two.new(1, nil)].each do |o|
  puts o.class
  show "map", o.map
  show "flat_map", o.flat_map
  show "each_with_index", o.each_with_index
  show "sort_by", o.sort_by
  show "max_by", o.max_by
  show "find", o.find
  show "each_slice", o.each_slice(2)
  show "each_cons", o.each_cons(2)
  show "each_with_object", o.each_with_object(0)
end

puts "-- asked when it is read"
e = b.map
s = b.each_slice(2)
b.n = 3
p e.size, s.size
b.n = nil
p e.size, s.size

puts "-- the receiver runs once"
def make
  puts "make"
  Two.new(1, 4)
end
p make.map.size
p make.each_slice(3).size

puts "-- a Range that has no size says so there"
f = Two.new(1.5, 4)
m = f.map
p m.to_a
begin
  m.size
rescue TypeError => x
  puts x.message
end
