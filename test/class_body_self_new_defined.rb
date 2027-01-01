# self.new in the body of a class that defines its own, and in a block that runs with another self
class Own
  def self.new(*a) = [:own, a]
  ONE = self.new(1)
  TWO = [self.new(2)]
end
class Below < Own
  THREE = self.new(3)
end
p Own::ONE, Own::TWO, Below::THREE

class Mixed
  def initialize(v) = @v = v
  String.class_eval { TEXT = self.new("text") }
  Array.instance_eval { ZEROS = self.new(2, 0) }
end
p Mixed::TEXT, Mixed::ZEROS

# the body of a Struct, where another class has a new of its own
Pair = Struct.new(:a) do
  self::ONE = self.new(1)
end
p Pair::ONE
