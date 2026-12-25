# A reopened Enumerable's inject called with &. is passed a method's Symbol as
# an argument, and nil is still nil.
module Enumerable
  def inject(*a, &b) = [a, !b.nil?]
  def reduce(*a, &b) = [:reduce, a, b.nil?]
end
class Bag
  include Enumerable
  def each = yield(1)
end

p [1, 2]&.inject(:max), (1..2)&.inject(:max), {a: 1}&.inject(1, :max), Bag.new&.inject(:max)
p [1, 2]&.reduce(:max), [1, 2]&.reduce(1, :+)
none = nil
p none&.inject(:max), none&.reduce(:+)
