# any?, all?, none? and one? without a block, on an object of a class with an #each: they stop #each at the element that
# settles them, with a pattern too, as CRuby does. The whole #each ran first.
class Counter
  include Enumerable
  attr_reader :seen
  def initialize(limit = nil) = (@limit = limit; @seen = 0)
  def each
    n = 0
    while @limit.nil? || n < @limit
      n += 1
      @seen = n
      yield n
    end
    self
  end
end

def try = (p yield) rescue puts("#{$!.class}: #{$!.message}")

c = Counter.new
p c.any?, c.seen
p c.none?, c.seen
p c.one?, c.seen
p c.all?(1..3), c.seen
p c.any?(2), c.seen
p c.none?(5), c.seen
p c.one?(1..9), c.seen
p c.any?(Integer), c.all?(String), c.seen
p c.any? { |x| x == 4 }, c.seen

few = Counter.new(3)
p few.any?, few.all?, few.none?, few.one?
p few.any?(9), few.all?(1..3), few.none?(9), few.one?(3), few.seen
p Counter.new(0).any?, Counter.new(0).all?, Counter.new(0).none?, Counter.new(0).one?
p Counter.new(1).one?, Counter.new(1).one?(Integer), Counter.new(1).one?(2)

# what a yield gives is one element: several values are an Array, none is nil
class Yields
  include Enumerable
  def initialize(kind) = @kind = kind
  def each
    case @kind
    when :two_nils then yield nil, nil
    when :nothing then yield
    when :pair then yield 1, 2
    when :array then yield [nil, nil]
    when :empty then yield []
    when :false_nil then yield false; yield nil
    when :late then yield nil; yield nil, 7; raise "read too far"
    end
  end
end
%i[two_nils nothing pair array empty false_nil].each do |k|
  y = Yields.new(k)
  p [k, y.any?, y.all?, y.none?, y.one?, y.any?(Array), y.all?(nil), y.none?(1), y.one?([1, 2])]
end
late = Yields.new(:late)
p late.any?, late.all?, late.none?, late.any?(Array)
try { late.one? }

# an ensure in the #each runs when the walk stops early, before the call answers
class Closing
  include Enumerable
  attr_reader :log
  def initialize = @log = []
  def each
    @log << :open
    [1, nil, 3].each { |x| @log << x; yield x }
  ensure
    @log << :closed
  end
end
class Doubled < Closing
  def each
    super { |x| yield x && x * 2 }
    @log << :past
  end
end
class Plain < Closing
  def each = super
end
a = Closing.new
p a.any?, a.log
b = Doubled.new
p b.all?, b.any?(6), b.log
d = Plain.new
p d.none?, d.one?, d.log

# a raise in the #each or in the pattern, a break of the caller's own loop, and a pattern read once, after the receiver
class Odd
  def ===(o) = (raise ArgumentError, "asked #{o}" if o == 2; o == 3)
end
try { Counter.new(3).any?(Odd.new) }
try { Counter.new(3).one?(1) }
$order = []
def recv = ($order << :recv; Counter.new(3))
def pat = ($order << :pat; 2)
p recv.any?(pat), $order
p [1, 2, 3].each { |i| break i if Counter.new.any?(i) }

# the class's own method, and one that calls super
class Own < Counter
  def any? = :own
  def all?(*) = super
end
p Own.new(3).any?, Own.new(3).none?, Own.new(3).all?, Own.new.all?(1..2)

class Reads
  include Enumerable
  def initialize(*v) = @v = v
  def each(&b) = @v.each(&b)
  def some = any?
  def every(x) = all?(x)
end
r = Reads.new(nil, "a", :b)
p r.any?, r.all?, r.some, r.every(NilClass), r.any?("a"), r.one?(Symbol), r.none?(/a/), r.any?(/A/i)
