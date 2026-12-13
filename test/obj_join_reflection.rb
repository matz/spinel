# Two subclasses of one class in a program that reaches objects by
# reflection (instance_variable_get, instance_eval, send): a slot that sees
# both keeps each object's own ivars and methods.

# instance_variable_get of an ivar only one subclass sets
class Model; end
class Forest < Model
  def initialize = @trees = [1, 2]
end
class Linear < Model
  def initialize = @alpha = 0.5
end
def model(i) = i.even? ? Forest.new : Linear.new
p model(0).instance_variable_get(:@trees), model(1).instance_variable_get(:@alpha)

# instance_eval reading a subclass's ivar
class Box
  def initialize(w) = @w = w
end
class Big < Box
  def initialize(w) = (super; @z = 5)
end
class Small < Box; end
def box(i) = i.even? ? Big.new(i + 2) : Small.new(i + 3)
p box(0).instance_eval { @z }, box(1).instance_eval { @w }

# send of a method only the subclasses define
class Op
  def initialize(w) = @w = w
  attr_reader :w
end
class Add < Op
  def go(x) = x + w
end
class Sub < Op
  def go(x) = x - w
end
def op(i) = i.even? ? Add.new(i + 2) : Sub.new(i + 3)
p op(0).send(:go, 1), op(1).public_send(:go, 1), op(0).method(:go).call(5)
