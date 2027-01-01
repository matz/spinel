# A reopening of ArithmeticSequence through a constant that holds it,
# beside a reopening of Enumerable, may hide a method: respond_to? on a
# step sequence in a boxed slot sees that.
module Enumerable
  def twice = 2
end
E = Enumerator::ArithmeticSequence
class E
  private def map = 0
end
p [(1..10).step(3), 1][0].respond_to?(:map)
