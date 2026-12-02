# A parameter and a return an inline RBS signature declares Integer, handed
# a boxed value that holds an Integer past the machine word: it is an
# Integer as declared, so the method answers it as CRuby does. Before, the
# word-sized parameter raised RangeError unboxing it.
class Calc
  #: (Integer) -> Integer
  def half(x)
    x / 2
  end

  # @rbs n: Integer
  # @rbs return: Integer
  def twice(n)
    n * 2
  end
end

c = Calc.new
p c.half(10)
p c.half([2**70, "s"].first)
p c.twice(3)
p c.twice([2**65, :a][0])
