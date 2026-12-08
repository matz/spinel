# The class Random held in a variable answers its class methods from the
# default generator, as a Random instance answers them from its own.
@object = Random
p @object.send(:rand).is_a?(Float)
p @object.send(:rand, 20).is_a?(Integer)
p @object.send(:rand, 1.5).is_a?(Float)
p @object.send(:bytes, 3).bytesize
p @object.send(:bytes, 0)
p @object.seed.is_a?(Integer)
@object = Random.new(42)
p @object.rand(100) == Random.new(42).rand(100)
