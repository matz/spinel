# A single class-valued call spans a miss, a class method and an alias.
Row = Struct.new(:x)
def build(k) = k.make(3)
begin
  p build(Row)
rescue NoMethodError
  p :missing
end
def Row.make(x) = x + 5
p build(Row)
k = Row
p k.make(4)
class << Row
  alias make []
end
p build(Row)
p k.make(5)

# The builtin fallback returns a class, the constructor an instance.
Label = Struct.new(:name)
def Label.answer = :class
class Label
  def answer = :instance
end
def invoke(k) = k.itself
p invoke(Label).answer
class << Label
  alias itself []
end
p invoke(Label).answer
