# A boxed receiver's dispatch too long to stay at its call site moves into a
# function so that several sites can share it (#4847). One with a single
# site, in a loop, shares nothing: the C compiler may inline it, whatever the
# length of the method's name.
class Forest
  def advance_the_model_once(x) = (x * 31 + 3) & 1048575
end
class Learner
  def advance_the_model_once(x) = (x * 17 + 4) & 1048575
end
class Holder
  def initialize(model) = @model = model
  attr_reader :model
end
h = Holder.new(ARGV.empty? ? Forest.new : Learner.new)
x = 1
100.times { x = h.model.advance_the_model_once(x) }
puts x
