# An Enumerable method's receiver, arguments and callable are evaluated in that order, all before #each runs.
class Two
  include Enumerable
  def each
    puts "walk"
    yield 1
    yield 2
    self
  end
end

def two = (puts "receiver"; Two.new)
def one = (puts "argument"; 1)
def list = (puts "argument"; [7, 8])
def kind = (puts "argument"; Integer)
def plus = (puts "operator"; :+)
def callable = (puts "callable"; proc { |v| v * 2 })

p two.count(one)
p two.min(one)
p two.max(one)
p two.drop(one)
p two.sum(one)
p two.sum(one, &callable)
p two.inject(one, :+)
p two.inject(one, plus)
p two.zip(list)
p two.zip(list, list)
p two.grep(kind)
p two.grep(kind) { |v| v + 1 }
p two.grep_v(kind)
p two.chain(list).to_a
p two.slice_before(kind).to_a
p two.map(&callable)
p two.flat_map(&callable)
p two.sort_by(&callable)
p two.group_by(&callable)
p two.uniq(&callable)

# a splat, and the method's own block passed on
def total(t, *a, &b) = t.sum(*a, &b)
p total(two, one)
p total(two, one) { |v| v * 3 }
def mapped(t, &b) = t.map(&b)
p mapped(two) { |v| v * 3 }

# the receiver may also be an Array
def rest(t) = t.drop(one)
p rest(two), rest([4, 5])

# under &. an argument is read only where the receiver is not nil
def maybe(t) = t&.sum(one)
p maybe(two), maybe(nil)

# a variable that #each assigns is read before it does
class Counting
  include Enumerable
  def each
    $seen += 10
    yield 1
  end
end
$seen = 1
p Counting.new.sum($seen), $seen
p Counting.new.inject($seen, :+), $seen

# and so is a local that a block #each calls assigns
class Calling
  include Enumerable
  def initialize(&b) = @b = b
  def each
    @b.call
    yield 1
    self
  end
end
x = 1
p Calling.new { x += 10 }.sum(x)
p x

# &c of an object asks for its Proc before the walk
class Times
  def initialize(v) = @v = v
  def to_proc
    puts "to_proc"
    v = @v
    proc { |a| a * v }
  end
end
c = Times.new(3)
p two.map(&c)

# a super hands its operands over the same way
class Overriding
  include Enumerable
  def each
    puts "each"
    yield 1
    yield 2
    yield 3
    self
  end
  def arg(n)
    puts "arg"
    n
  end
  def sum(n = 0) = super(arg(n + 1))
  def min(n) = super(n + 1)
  def first(n) = super(arg(n))
  def inject(n, m) = super(arg(n), m)
  def map(&b) = super(&b)
end
o = Overriding.new
p o.sum(1)
p o.min(1)
p o.first(2)
p o.inject(5, :+)
p o.map { |v| v + 1 }

# no receiver: the class's own methods call Enumerable's on self
class Selfish
  include Enumerable
  def initialize = @n = 1
  def each
    puts "each"
    @n = 2
    yield 1
    yield 2
    yield 3
  end
  def arg(n) = (puts "arg #{n}"; n)
  def rest = drop(arg(1))
  def rest_read = drop(@n)
  def has = include?(arg(3))
  def pairs = zip([arg(4), 5, 6])
  def total = sum(arg(5))
  def low = min(arg(2))
  def folded = reduce(arg(7), :+)
  def twice = drop(arg(1)).map { |v| v * 2 }
  def round = cycle(arg(1)) { |v| p v }
end
p Selfish.new.rest
p Selfish.new.rest_read
p Selfish.new.has
p Selfish.new.pairs
p Selfish.new.total
p Selfish.new.low
p Selfish.new.folded
p Selfish.new.twice
Selfish.new.round

# a keyword operand reads its variable ahead of the walk too
class Caller
  include Enumerable
  def initialize(b) = @b = b
  def each
    @b.call
    yield({ "s" => 1 })
    yield({ "s" => 11 })
    yield({ "s" => 11 })
  end
end
def keyword_value
  x = 1
  Caller.new(-> { x = 11 }).count("s" => x)
end
def keyword_key
  x = "s"
  Caller.new(-> { x = "t" }).count(x => 11)
end
p keyword_value
p keyword_key
