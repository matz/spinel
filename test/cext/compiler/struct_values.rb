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
