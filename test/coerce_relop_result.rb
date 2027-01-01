class Operand
  def coerce(other)
    [self, other]
  end

  def <=(other) = other
  def <(other) = :less
  def >=(other) = "greater"
  def >(other) = false
end

p 3 <= Operand.new
p 3 < Operand.new
operand = Operand.new
p 3 >= operand
p 3 > Operand.new

values = [Operand.new, 4]
p 3 < values[0]
p 3 < values[1]

class Term
  def coerce(other) = [self, other]
  def <=(other) = [other]
  def >=(other) = nil
end

p 3 <= Term.new
p :yes if 3 <= Term.new
begin
  p 3 >= Term.new
rescue ArgumentError
  p :error
end

# a comparison that is only a condition reads the truth of the answer
class Answer
  def initialize(value) = @value = value
  def coerce(other) = [self, other]
  def <(other) = @value
end

def test(answer)
  taken = []
  taken << :if if 3 < answer
  taken << :unless unless 3 < answer
  taken << (3 < answer ? :then : :else)
  taken << :not if !(3 < answer)
  taken << :and if 4 > 3 && 3 < answer
  taken << ((3 < answer) && :value) << ((3 < answer) || :other)
  while 3 < answer
    taken << :while
    break
  end
  taken
end

p test(Answer.new(false)), test(Answer.new([]))
begin
  test(Answer.new(nil))
rescue ArgumentError => e
  p e.message
end
