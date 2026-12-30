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
