# A reopening of ArithmeticSequence that aliases respond_to? to a program
# method: that method answers for a step sequence in a boxed slot.
class Enumerator::ArithmeticSequence
  def no(*) = false
  alias respond_to? no
end
p [(1..4).step(2), 0][0].respond_to?(:map)
