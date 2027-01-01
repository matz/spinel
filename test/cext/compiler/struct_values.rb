require_relative "struct_values"

made = StructValues.make(1, "bytes")
p made, made.class, made.type, made.payload, StructValues::VERSION
p StructValues::Pair.members
p made == StructValues::Pair.new(1, "bytes"), made.to_a
p StructValues.parts(made)
p StructValues.parts(StructValues::Pair.new(:a, [2]))
made.payload = "other"
p StructValues.parts(made)

Point = Struct.new(:x, :y)
point = Point.new(1, "two")
p StructValues.read_at(made, :payload)
p StructValues.member(point, :y)
[:x, "y", 0, -1, :z, 2, -3].each do |key|
  begin
    p StructValues.read_at(point, key)
  rescue NameError, IndexError => e
    p e.class, e.message
  end
end
p StructValues.write_at(point, :x, 5)
p StructValues.write_at(point, -1, nil), point.to_a
begin
  StructValues.write_at(point.freeze, :x, 3)
rescue FrozenError => e
  p e.class
end
p StructValues.describe(point), StructValues.describe(made)

p StructValues.alloc(StructValues::Pair, [3, "x"])
p StructValues.alloc(StructValues::Pair, [:only])
p StructValues.alloc(StructValues::Pair, [])
begin
  p StructValues.alloc(StructValues::Pair, [1, 2, 3])
rescue ArgumentError => e
  puts e.message
end
Point = Struct.new(:x, :y)
p StructValues.alloc(Point, [1, 2]).to_a
Named = Struct.new(:value)
def Named.new(*) = :override
p StructValues.alloc(Named, [5])
p Named.new(5)
Doubled = Struct.new(:value) do
  def initialize(x) = super(x * 2)
end
p StructValues.alloc(Doubled, [7])
class Values < Array; end
p StructValues.alloc(Point, Values.new([1, 2])).to_a, StructValues.alloc(Point, Values.new(["a", "b"])).to_a
p StructValues.alloc(Point, Values.new([1.5, 2.5])).to_a, StructValues.alloc(Point, Values.new([:a, 1])).to_a
mixed = [[1, 2], "s", Values.new([3, 4]), [0.5, 1.5]]
p StructValues.alloc(Point, mixed[0]).to_a, StructValues.alloc(Point, mixed[2]).to_a, StructValues.alloc(Point, mixed[3]).to_a
class Holder
  attr_reader :list
  def initialize(list) = @list = list
end
class Ints
  def list = [8, 9]
end
class Subs
  def list = Values.new([6, 7])
end
p StructValues.alloc_from(Point, Holder.new([1, 2])).to_a, StructValues.alloc_from(Point, Ints.new).to_a
p StructValues.alloc_from(Point, Subs.new).to_a
# initialize takes the caller's block
Called = Struct.new(:callback) do
  def initialize(first, &callback) = super(callback || first)
end
called = StructValues.alloc(Called, [nil]) { |x| x + 1 }
p called.callback.call(4), StructValues.alloc(Called, [3]).callback
Yielded = Struct.new(:value) do
  def initialize(x) = super(block_given? ? yield(x) : x)
end
p StructValues.alloc(Yielded, [5]) { |x| x * 10 }, StructValues.alloc(Yielded, [5])
p StructValues.alloc(Point, [1, 2]) { raise "not called" }.to_a
given = proc { |x| x - 1 }
p StructValues.alloc(Yielded, [5], &given), StructValues.alloc(Called, [nil], &given).callback.equal?(given)
