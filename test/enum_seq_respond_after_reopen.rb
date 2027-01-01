# A program that reopens Enumerable or Enumerator only to add methods
# keeps what respond_to? says for a step sequence's own methods and for
# Enumerable's, and sees the added ones.
module Enumerable
  def begin = "mine"
  def twice = 2
end
class Enumerator
  def thrice = 3
end
E = Enumerable
module E
  def four = 4
end
a = [(1..10).step(3), 1]
p a[0].respond_to?(:begin), a[0].respond_to?(:size), a[0].respond_to?(:map)
p a[0].respond_to?(:end), a[0].respond_to?(:exclude_end?), a[0].respond_to?(:with_index)
p a[0].respond_to?(:twice), a[0].respond_to?(:thrice), a[0].respond_to?(:four)
p a[0].respond_to?(:nope), a[0].twice
b = [1.step(9, 4), 0]
p %i[begin last map each].map { |m| b[0].respond_to?(m) }
