# A call that runs before the program reopens Enumerable gets the builtin's
# own method, and the same call run after it gets the program's.
class Bag
  include Enumerable
  def each
    yield 3
    yield 1
  end
  def inspect = "bag"
  def total = sum
end

def sum_of(e) = e.sum
def least(e) = e.min_by { |x| x }
def values(h) = h.map { |k, v| v }
def pick(i) = [Bag.new, [3, 1], (1..2)][i]
def show = p(yield)

2.times do
  show { sum_of(Bag.new) }
  show { Bag.new.total }
  show { Bag.new.send(:sum) }
  show { least([3, 1]) }
  show { least(Bag.new) }
  show { values({ a: 1 }) }
  show { { a: 1 }.each_entry { |x| x } }
  show { { a: 1 }.each_slice(2) { |x| x } }
  show { { a: 1 }.zip([1]) }
  show { [3, 1].group_by { |x| x > 1 } }
  show { Bag.new.flat_map { |x| [x, x] } }
  3.times do |i|
    show { pick(i).min_by { |x| -x } }
    show { pick(i).reduce(&:-) }
    show { pick(i).reduce(5, :+) }
    show { pick(i).reduce(1) { |a, b| a - b } }
  end
  show { [3, 1].group_by }
  show { Bag.new.group_by }
  show { Bag.new.flat_map }
end

module Enumerable
  def sum = :my_sum
  def min_by(n = nil) = [:my_min_by, n]
  def map = :my_map
  def each_entry = :my_each_entry
  def each_slice(n) = [:my_each_slice, n]
  def zip(*a) = [:my_zip, a]
  def group_by = :my_group_by
  def flat_map = :my_flat_map
  def reduce(*a) = [:my_reduce, a]
end

show { sum_of(Bag.new) }
show { Bag.new.total }
show { Bag.new.send(:sum) }
show { least([3, 1]) }
show { least(Bag.new) }
show { { a: 1 }.each_entry { |x| x } }
show { { a: 1 }.each_slice(2) { |x| x } }
show { { a: 1 }.zip([1]) }
show { [3, 1].group_by { |x| x > 1 } }
show { Bag.new.flat_map { |x| [x, x] } }
3.times do |i|
  show { pick(i).min_by { |x| -x } }
  show { pick(i).reduce(&:-) }
  show { pick(i).reduce(5, :+) }
  show { pick(i).reduce(1) { |a, b| a - b } }
end
