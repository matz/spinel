class Builder
  def new(depth, &block)
    return yield :done if depth == 0
    new(depth - 1, &block)
  end
end

FACTORY = Builder.new
module Store
  FACTORY = Builder.new
end

def forward(&block)
  FACTORY.new(2, &block)
end

def nested(&block)
  Store::FACTORY.new(1, &block)
end

def use
  forward { |value| p value }
  nested { |value| return value }
  :miss
end
p use

# A defined receiver with no new runs the arguments. A missing leaf
# raises NameError before they run.
NUMBER = 1
begin
  NUMBER.new(p(:argument))
rescue NoMethodError => e
  p e.class
end
begin
  Store::NUMBER.new(p(:unexpected))
rescue NameError => e
  p e.class
end

module Store
  RuntimeError = Builder.new
end
p Store::RuntimeError.new(1) { |value| value }

module Store
  module Hidden
    FACTORY = Builder.new
  end
  private_constant :Hidden
end
begin
  Store::Hidden::FACTORY.new(p(:unexpected))
rescue NameError => e
  p e.class
end

class Factory
  def new(x) = x
end
module Store
  Hash = Factory.new
end
def default_factory(x = Store::Hash.new(8)) = x
p Store::Hash.new(7), default_factory

module Other
  Hash = Object.new
end
begin
  p Other::Hash.new(3)
rescue NoMethodError => e
  p e.name
end

module Local
  Array = Factory.new
  p Array.new(9)
end

# Named builtin methods must also respect the resolved receiver.
module Local
  Thread = Factory.new
  p Thread.new(10) { 0 } + 1
end
p Local::Thread.new(11) { 0 } + 1
p Thread.new { 13 }.value
