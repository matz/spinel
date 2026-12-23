# The Array holds a Field, but no stream calls its read or write.
class Model
  def initialize(n) = @n = n
  attr_reader :n
end
class Forest < Model; end
class Learner < Model; end

class Holder
  def initialize(model) = @model = model
  attr_reader :model
end

class Field
  def initialize(klass) = @klass = klass
  def read(v) = @klass.new(v)
  def write(type, v) = type.new(v)
end

fields = [Field.new(Holder)]
a = fields[0].read(Forest.new(3))
b = fields[0].write(Holder, Learner.new(4))
p a.model.n + b.model.n
