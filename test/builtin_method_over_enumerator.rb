# An Enumerator's iterators given a builtin value's Method as the block hand
# it each step's value, whatever its type.
rows = [[1, 2]]
m = rows.method(:include?)
p [1, 2, 3].each_slice(2).map(&m)
p [1, 2, 3].each_slice(2).collect(&rows.method(:include?))
p [1, 2, 3].each_slice(2).find(&m)
p [1, 2, 3].each_slice(2).detect(&rows.method(:include?))
p [1, 2, 3].each_slice(2).take_while(&m)
p [1, 2, 3].each_slice(2).take_while(&rows.method(:include?))
p [1, 2, 3].each_slice(2).select(&m)

p [1, 2, 3].each_cons(2).map(&rows.method(:index))
p (1..4).each_slice(2).map(&rows.method(:index))
p [1, 2].each_slice(1).map(&{ [1] => :a }.method(:[]))
p [1, 2].each_slice(1).map(&"a".method(:eql?))
p "ab".each_char.map(&{ "a" => 1 }.method(:[]))
p [1, 2].each_slice(1).map(&{ 1 => :a }.method(:values_at))

# the receiver runs ahead of the operand
def steps
  puts "receiver"
  [1, 2, 3].each_slice(2)
end
def pairs
  puts "block"
  [[1, 2]]
end
p steps.map(&pairs.method(:include?))
p steps.select(&pairs.method(:include?))

# an Enumerator held in a local, whose steps may be several values
e = [1, 2, 3].each_slice(2)
p e.map(&[[1, 2]].method(:include?))
p e.find(&rows.method(:include?))
p e.flat_map(&rows.method(:include?))
h = {}
[:a, "b"].each_with_index.each(&h.method(:store))
p h
begin
  e.map(&h.method(:store))
rescue ArgumentError => err
  puts err.message
end

# the receiver runs before the block argument is read, which it may rebind
class Turned
  attr_reader :items
  def initialize
    @list = [1]
    @f = proc { |x| [1, x] }
    @items = []
  end
  def fill(other)
    @items = other.items
    self
  end
  def push(x)
    @items << x
    self
  end
  def turn
    @list = [2]
    @f = proc { |x| [2, x] }
    @items
  end
  def in_list = turn.map(&@list.method(:include?))
  def kept = turn.select(&@list.method(:include?))
  def sliced = turn.each_slice(1).map(&[@list].method(:include?))
  def by_proc = turn.map(&@f)
end
full = Turned.new.push(2)
p Turned.new.fill(full).in_list, Turned.new.fill(full).kept
p Turned.new.fill(full).sliced, Turned.new.fill(full).by_proc
