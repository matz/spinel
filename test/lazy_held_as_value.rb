# An Enumerator::Lazy that no call forces where it is written: returned from a
# method, held in a variable, a constant or a container, passed as an argument.
def evens(a) = a.lazy.select(&:even?)
p evens([1, 2, 4]).map { |x| x + 1 }.to_a
p evens(1..).first(2)

module Enumerable
  def odds = lazy.reject(&:even?)
end
p [1, 2, 3].odds.first(1)

def doubled = (1..).lazy.map { |x| x * 2 }
x = doubled
p x.first(2), x.first(3), x.include?(6), x.find { |v| v > 7 }

def take_two(l) = l.first(2)
p take_two((1..).lazy.map { |v| v * 3 })
p take_two((1..Float::INFINITY).lazy)

h = { l: [1, 2].lazy.map { |v| v + 1 } }
p h[:l].to_a, [[3].lazy, [4].lazy.map { |v| v }].map(&:to_a)

def either(c) = c ? [1].lazy : [2].lazy.map { |v| v + 1 }
p either(true).to_a, either(false).to_a

class Gadget
  def initialize = @lazy = [1, 2, 3].lazy
  def all = @lazy.to_a
end
p Gadget.new.all
$lazy = [1, 2, 3].lazy
p $lazy.map { |v| v + 1 }.to_a
COUNT = (1..).lazy.map { |v| v + 1 }
p COUNT.first(2), COUNT

# a boxed source
def any(v) = v.lazy
p any(1..).first(2), any([]).to_a, any({ a: 1 }).to_a, any([1].each).map { |v| v }.to_a
begin
  any(5)
rescue NoMethodError => e
  puts e.message
end

# the values of one yield, together and apart
class Many
  include Enumerable
  def each
    yield 1, 2
    yield 3
    yield
    yield [4, 5]
    :done
  end
end
l = Many.new.lazy
l = l.lazy if l.nil?
p l.map { |a| a }.to_a, l.map { |a, b| [a, b] }.to_a, l.to_a
p l.select { |a| p a; true }.map { |a| a }.to_a, l.reject { |a, b| b }.to_a
p l.first, l.first(2), l.take(1).map { |a| a }.to_a
p l.each { |*a| p a }
p l.select { |a| true }.each { |a, b| p [a, b] }

# each element runs through the stages before the next is read, once a force
noisy = evens(1..).map { |v| print v, " "; v }.take(2)
p noisy.to_a, noisy.first, noisy.first(5)
p evens([1, 2, 3, 4]).take(0).to_a

# in place, but forced by a call the pipeline does not fuse
p (1..).lazy.map { _1 * 2 }.each_slice(2) { |a| break a if a[0] > 7 }
p (1..).lazy.each_slice(2).map { |v| v.sum }.first(2)
p any(1..5).each_slice(2).to_a, any(1..5).each_cons(3).to_a
p((1..3).lazy.each { })

# what it is
e = evens([1, 2])
p e, e.take(2), any(1..), any([1]).collect { }.filter { }.find_all { }
p e.class, e.is_a?(Enumerator), Enumerator === e, Enumerator::Lazy === e, e.is_a?(Enumerable), Enumerator === 5
case e
when String then p :string
when Enumerator then p :enumerator
end
p any([1, 2]).size, any(1..).size, any([1, 2]).map { 1 }.size, e.size, any(1..).take(3).size, any(1..5).each_slice(2).size
p e.sum, e.count, e.min, e.reduce(:+), e.to_set, e.each_with_object([]) { |v, a| a << v }
[:map, :collect, :select, :filter, :reject, :find_all].each do |m|
  e.public_send(m)
rescue ArgumentError => err
  puts err.message
end
[-1, "a", nil].each do |n|
  e.take(n)
rescue ArgumentError, TypeError => err
  p err
end
