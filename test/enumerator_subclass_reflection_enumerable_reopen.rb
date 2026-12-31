# A program that reopens Enumerable with a method that ArithmeticSequence
# also has (begin) keeps the sequence's own answer in respond_to?.
module Enumerable
  def begin = :enum_begin
  def zz = :zz
end
s = (1..10).step(3)
c = [1].each.chain([2])
p [s, c, 1].map { _1.respond_to?(:begin) }
p [s, c, 1].map { _1.respond_to?(:zz) }
