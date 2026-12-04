# The block of select, map, reject, each_slice and each_cons on a class that
# includes Enumerable runs as each element is yielded, not after #each has
# run to its end: the side effects of #each and of the block interleave, and
# a raise in the block stops #each where it is.
class Pair
  include Enumerable
  def each
    puts "yield 1"
    yield 1
    puts "yield 2"
    yield 2
  end
end

Pair.new.select { |x| puts "block #{x}" }
Pair.new.each_slice(1) { |s| puts "slice #{s}" }
p Pair.new.map { |x| puts "map #{x}"; x * 2 }
p Pair.new.reject { |x| puts "reject #{x}"; x == 1 }
p Pair.new.each_cons(2) { |c| puts "cons #{c}" }.class

class Step
  include Enumerable
  attr_reader :current
  def initialize(*args)
    @args = args
    @current = nil
  end
  def each
    @args.each do |x|
      @current = x
      yield x
    end
  end
  def evens
    select { |x| x.even? }
  end
end

a = Step.new(1, 2, "3", 4)
begin
  a.select { |x| x + 1 }
rescue TypeError => e
  p e.class
end
p a.current

a = Step.new(1, 2, 3, 4)
p a.map { |x| break x * 100 if x == 2; x }
p a.current
p Step.new(1, 2, 3).reject { |x| x.odd? }
p Step.new(1, 2, 3, 4, 5).each_slice(2) { |s| p s }.class
p Step.new(3, 1, 2).collect { |x| x.to_s }
p Step.new(3, 1, 2).filter { |x| x > 1 }
p Step.new(3, 1, 2).find_all { |x| x < 3 }
p Step.new(1, 2, 3, 4).evens
begin
  Step.new(1).each_slice(0) { |s| p s }
rescue ArgumentError => e
  p e.message
end
begin
  Step.new(1).each_cons(0) { |s| p s }
rescue ArgumentError => e
  p e.message
end

def first_big(e)
  e.map { |x| return x if x > 1; x }
  :none
end
p first_big(Step.new(1, 5, 9))

# several values per yield: map's block takes them as yielded, the others
# the element Enumerable packs them into
class KV
  include Enumerable
  def each
    puts "kv"
    yield 2, 5
    puts "kv"
    yield 6, 7
  end
end
kv = KV.new
p kv.map { |x| x }
p kv.map { |x, y| y }
p kv.select { |x| x[1] > 5 }
p kv.reject { |x, y| y > 5 }
kv.each_slice(1) { |s| p s }

class Mixed
  include Enumerable
  def each
    puts "mixed"
    yield 2, 5
    yield 6
    yield
  end
end
m = Mixed.new
p m.map { |x| x }
p m.select { |x| x }
p m.each_slice(2) { |s| p s }.class

# the class gets no method of its own for these
p Step.instance_methods(false).sort, Step.new.respond_to?(:select)
