# A dispatch with a single site in a method's loop is the C compiler's to
# inline. In a library it is not: the host may call the method on a thread
# with a small stack.
class Forest
  def advance_the_model_once(x) = (x * 31 + 3) & 1048575
end
class Learner
  def advance_the_model_once(x) = (x * 17 + 4) & 1048575
end
class Runner
  MODELS = [Forest.new, Learner.new]
  def self.run(n)
    x = n
    4.times { |i| x = MODELS[i % 2].advance_the_model_once(x) }
    x
  end
end
puts Runner.run(3)
