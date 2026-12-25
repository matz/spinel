# Enumerable over an object's own each: the block's arguments, the helpers and the sizes
class Bare
  include Enumerable
  def initialize(n) = @n = n
  def each
    @n.times { yield }
    self
  end
end

class Vals
  include Enumerable
  def initialize(*v) = @v = v
  def each
    @v.each { |x| yield x }
    self
  end
end

class Sized < Vals
  def size = 7
end

class Pairs
  include Enumerable
  def each
    yield 1, 2
    yield [3, 4]
    self
  end
end

def seen
  log = []
  yield log
  p log
end

%i[map collect filter_map select filter find_all reject partition uniq count find detect find_index take_while
   any? all? none? one? each_with_index sum max min minmax sort_by each_entry].each do |m|
  [Bare.new(2), Pairs.new].each do |o|
    seen do |log|
      o.__send__(m) { |*a| log << a; m == :sum || m == :max || m == :min || m == :minmax ? 0 : false }
    rescue TypeError, NoMethodError => e
      puts e.class
    end
  end
end
seen { |log| Bare.new(2).each_with_object(:m) { |*a| log << a } }
seen { |log| Bare.new(2).inject(0) { |*a| log << a; 0 } }
seen { |log| Bare.new(2).cycle(2) { |*a| log << a } }
seen { |log| Pairs.new.cycle(2) { |*a| log << a } }

(0..7).each do |n|
  [[*1..n], [*1..n].reverse, [3, 1, 4, 1, 5, 9, 2].first(n)].each do |v|
    log = []
    r = Vals.new(*v).minmax { |x, y| log << [x, y]; x <=> y }
    p [r, log]
  end
end
begin
  Vals.new(1, 2).minmax { nil }
rescue ArgumentError => e
  puts e.message
end

# the size converts once at the call, and a String count of cycle is a TypeError
class Two
  def to_int
    puts "to_int"
    2
  end
end
p Sized.new(1, 2, 3).each_slice(Two.new).class
p Vals.new(1, 2, 3).each_cons(Two.new).class
begin
  Vals.new(1).cycle("2") { }
rescue TypeError => e
  puts e.message
end

# the Enumerator of partition and group_by has the receiver's size
[Sized.new(1, 2), Vals.new(1, 2)].each do |o|
  p o.partition.size, o.group_by.size
end
p Sized.new(1, 2).partition.each(&:odd?)
