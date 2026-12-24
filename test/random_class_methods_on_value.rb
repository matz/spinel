# Random's class methods called on a value that holds Random among other
# objects answer as on the constant.
k = [Random, []][0]
p k.urandom(8).length
p k.bytes(5).length
p k.new_seed.class
p k.rand(1)
j = Random
j = nil if ARGV.size > 99
p j.urandom(3).bytesize
v = [Random, "text"][1]
p v.bytes.length
