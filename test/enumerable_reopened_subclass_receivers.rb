# A program's Enumerable method under an Array or a Hash subclass that has an
# #each of its own: Array and Hash still answer for the names they define, and
# the reopening answers for the others, whichever side of it the call runs on.
class Sub < Array
  def each
    yield 7
  end
end

class HSub < Hash
  def each
    yield :z, 9
    self
  end
end

def show
  p yield
rescue ArgumentError, NoMethodError => e
  p e.class
end

def sub = Sub.new([5, 6])
def hsub = HSub[{ a: 1, b: 2 }]

show { sub.each_slice(2) { |x| x } }
show { sub.each_slice(3) }
show { sub.min_by { |x| x.to_s } }
show { sub.group_by { |x| x } }
show { sub.reduce(1) { |a, b| a } }
show { sub.each_entry { |x| x } }
show { sub.find { |x| x } }
show { hsub.each_slice(2) { |x| x } }
show { hsub.min_by { |x| x.to_s } }
show { hsub.group_by { |x| x } }
show { hsub.reduce { |a, b| b } }
show { hsub.each_entry { |x| x } }

module Enumerable
  def each_slice(n) = [n, block_given? ? yield(n) : to_a]
  def min_by(n = nil) = [:mb, n, yield(1)]
  def group_by = { all: to_a, b: block_given? }
  def reduce(*a) = [a, yield(1, 2)]
  def each_entry(*a) = yield(a)
end

show { sub.each_slice(2) { |x| x } }
show { sub.each_slice(3) }
show { sub.min_by { |x| x.to_s } }
show { sub.group_by { |x| x } }
show { sub.reduce(1) { |a, b| a } }
show { sub.each_entry { |x| x } }
show { sub.find { |x| x } }
show { hsub.each_slice(2) { |x| x } }
show { hsub.min_by { |x| x.to_s } }
show { hsub.group_by { |x| x } }
show { hsub.reduce { |a, b| b } }
show { hsub.each_entry { |x| x } }
