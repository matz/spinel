# A dispatch with a single site that stays out of line all the same: one no
# loop runs, and, since the program starts a Thread, one in a method's loop,
# whose frame a recursion on the thread's small stack may repeat. The one in
# the top level's own loop is on no such stack.
class Forest
  def advance_the_model_once(x) = (x * 31 + 3) & 1048575
  def finish_the_model_at_last(x) = (x * 7 + 3) & 1048575
  def measure_the_model_again(x) = (x * 5 + 3) & 1048575
end
class Learner
  def advance_the_model_once(x) = (x * 17 + 4) & 1048575
  def finish_the_model_at_last(x) = (x * 3 + 4) & 1048575
  def measure_the_model_again(x) = (x * 9 + 4) & 1048575
end
class Holder
  def initialize(model) = @model = model
  attr_reader :model
end
def measure(h, x)
  3.times { x = h.model.measure_the_model_again(x) }
  x
end
h = Holder.new(ARGV.empty? ? Forest.new : Learner.new)
x = 1
100.times { x = h.model.advance_the_model_once(x) }
x = h.model.finish_the_model_at_last(x)
puts Thread.new { measure(h, x) }.value
