# A super into Enumerable's method with no block answers an Enumerator that calls
# the method again, the class's own or one below it, as to_enum would.
class Own
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def min_by(*n)
    puts "own min_by #{n}"
    super
  end
  def max_by(*n)
    puts "own max_by #{n}"
    super
  end
  def minmax_by
    puts "own minmax_by"
    super
  end
  def each_slice(n)
    puts "own each_slice #{n}"
    super
  end
  def group_by
    puts "own group_by"
    super
  end
end
o = Own.new(3, 1, 2)
e = o.min_by(2)
p e.each { |x| -x }
p o.max_by(2).each { |x| -x }
p o.min_by.each { |x| -x }
p o.max_by.each { |x| -x }
p o.minmax_by.each { |x| -x }
p o.each_slice(2).to_a
p o.group_by.each { |x| x.odd? }
p o.min_by.with_index { |x, i| -i }

# order of calls, names, sizes, subclasses, modules, next, aliases and argument evaluation
module Loud
  def map
    puts "loud map"
    super
  end
  def each_cons(n)
    puts "loud cons #{n}"
    super
  end
end
class Ls
  include Enumerable
  include Loud
  def initialize(*a) = @a = a
  def each(&b)
    @a.each(&b)
    self
  end
  def each_with_object(m)
    puts "ewo"
    super
  end
  def collect(&b)
    puts "collect"
    super(&b)
  end
  def flat_map
    puts "flat_map"
    super()
  end
  def detect(d = nil)
    puts "detect"
    super
  end
  def find_index(*v)
    puts "find_index #{v}"
    super
  end
  def sort_by
    puts "sort_by"
    r = super
    puts r.class
    r
  end
  def each_slice(n)
    puts "slice #{n}"
    n += 1
    super(n)
  end
  def partition(&nope) = super
  def each_with_index(&) = super(&)
  def reject = super { |x| x == 1 }
  def filter_map = super(&nil)
end
class Sub < Ls
  def map
    puts "sub map"
    super
  end
  def sort_by
    puts "sub sort_by"
    super
  end
end
l = Ls.new(3, 1, 2)
s = Sub.new(5, 4)
p l.map.with_index { |x, i| [x, i] }
p s.map.with_index.to_a
e = s.map
p e.next, e.next
begin
  e.next
rescue StopIteration
  puts "stop"
end
p l.each_cons(2).to_a, l.each_cons(2).size
p l.each_with_object([]).each { |x, m| m << x }
p l.collect.each { |x| x + 1 }, l.flat_map.each { |x| [x, x] }
p l.detect.each { |x| x < 3 }
p l.find_index.each { |x| x == 1 }, l.find_index(2)
p l.sort_by.each { |x| x }, s.sort_by.each { |x| x }
p l.each_slice(1).each { |x| p x }.class
p l.partition.each { |x| x > 1 }, l.each_with_index.map { |x, i| x * i }, l.reject
p l.filter_map.class
p l.map.size, s.map.size
puts l.each_with_object(1).inspect.sub(/#<Ls.*?>/, "L"), l.each_slice(4).inspect.sub(/#<Ls.*?>/, "L")
[l, [1, 2], (1..2)].each { |o| p o.map.with_index { |x, i| x + i }, o.each_slice(1).to_a }

class Sized
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def size = 7
  def map = super
  def select = super
  def group_by = super
  def each_slice(n) = super
  def each_with_index = super
  def find = super
  def min_by(n = nil) = super
end
z = Sized.new(3, 1, 2)
p z.map.size, z.select.size, z.group_by.size, z.each_slice(2).size, z.each_with_index.size, z.find.size, z.min_by.size, z.min_by(2).size
puts z.map.inspect.sub(/#<Sized.*?>/, "L"), z.each_slice(2).inspect.sub(/#<Sized.*?>/, "L"), z.min_by(2).inspect.sub(/#<Sized.*?>/, "L"), z.min_by.inspect.sub(/#<Sized.*?>/, "L")
p z.map.with_index { |x, i| x * i }, z.map.next, z.each_slice(2).next, z.select.with_index { |x, i| i > 0 }

class Base
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b)
    @a.each(&b)
    self
  end
  def sort_by
    puts "sort_by"
    r = super
    puts r.class
    r
  end
end
class Below < Base
  def sort_by
    puts "sub sort_by"
    super
  end
end
p Base.new(3, 1).sort_by.each { |x| x }
p Below.new(5, 4).sort_by.each { |x| x }
