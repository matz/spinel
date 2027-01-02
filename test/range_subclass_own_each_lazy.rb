# ...whose class has an each or a lazy of its own
class E < Range
  def each
    yield 7
    yield 8
  end
end
class L < Range
  def lazy = [:mine]
end
p E.new(1, 3).lazy.map { |x| x * 2 }.to_a, L.new(1, 3).lazy
# ...by an attr_reader, the class's or one above it
class Read < Range
  attr_reader :lazy
  def initialize(a, b)
    super
    @lazy = [:read]
  end
end
class Below < Read; end
p Read.new(1, 3).lazy, Below.new(1, 3).lazy
