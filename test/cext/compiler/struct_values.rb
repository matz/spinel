require_relative "struct_values"

made = StructValues.make(1, "bytes")
p made, made.class, made.type, made.payload, StructValues::VERSION
p StructValues::Pair.members
p made == StructValues::Pair.new(1, "bytes"), made.to_a
p StructValues.parts(made)
p StructValues.parts(StructValues::Pair.new(:a, [2]))
made.payload = "other"
p StructValues.parts(made)
