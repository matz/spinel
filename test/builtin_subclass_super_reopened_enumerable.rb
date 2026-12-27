# A super in a subclass of Array or Hash reaches the method a reopening of Enumerable adds, or has in place of the
# builtin's Enumerable one; the builtin class's own method (first, select) still comes ahead of it
module Enumerable
  def each_slice(n) = "slice#{n}"
  def each_with_index(*a) = "mine"
  def tally2(k = 1) = "t#{k}#{map { |x| x }}"
  def first(*a) = "never"
end
class L < Array
  def each_slice(n) = super
  def each_with_index(*a, &b) = super
  def tally2(k = 3) = super
  def first(*a) = super
  def go = tally2
end
l = L.new([5, 6])
p l.each_slice(2), l.each_with_index { |x| p x }, l.tally2, l.go, l.tally2(4), l.first, l.first(1)
class H < Hash
  def tally2(k = 5) = super(k)
end
h = H.new
h[:a] = 1
p h.tally2, [1].tally2, { b: 1 }.tally2
