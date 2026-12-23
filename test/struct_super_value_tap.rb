# super in the initialize of a Struct.new block answers nil, which a
# tap or then takes as its receiver.
Pair = Struct.new(:x, :y) do
  def initialize(x, y)
    (super).tap { }
  end
end
p Pair.new(1, 2)
Tri = Struct.new(:a, :b, :c) do
  def initialize(a, b)
    super(a, b, a + b).tap { |v| p v }
  end
end
p Tri.new(1, 2)
