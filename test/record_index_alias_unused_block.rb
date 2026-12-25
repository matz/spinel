Row = Struct.new(:value)
class << Row
  alias new []
  def [](value) = :override
end
p Row.new(3)
p Row.new(3) { 1 }
k = Row
p k.new(2)
p k.new(2) { |b| b }

Pt = Struct.new(:x) { }
class << Pt
  alias saved []
  protected :saved
end
class Runner
  def self.wrap(&b)
    begin
      yield
    rescue NoMethodError => e
    end
    Pt.instance_exec(&b)
  end
end
p Runner.wrap { Pt.saved(1) { |*| break 9 }.x }

# a name the alias takes over keeps the block of the method it had before
Cell = Struct.new(:v)
class << Cell
  def make(x) = [yield(x), 0]
end
def make_five = Cell.make(5) { |x| x * 2 }
p Cell.make(1) { |x| x + 1 }
p make_five
class << Cell
  alias make []
  def [](v) = :over
end
p Cell.make(1) { |x| x + 1 }
p make_five
