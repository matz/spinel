# The Random class held where its value is boxed answers rand, bytes and
# seed from its default generator, as the constant does
@object = Random
p @object.bytes(3).size
p @object.send(:bytes, 1).instance_of?(String)
p @object.rand.is_a?(Float)
p @object.rand(10).between?(0, 9)
p @object.seed.is_a?(Integer)
@object = Random.new(5)
p @object.rand(100) == Random.new(5).rand(100)
