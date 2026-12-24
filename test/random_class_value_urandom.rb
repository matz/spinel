# Random.urandom and Random.new_seed on the class held in a value of more
# than one type: the class-value split needs their rows in the builtin
# class-method table, as it has Random.rand's.
p [Random, []][0].urandom(8).length
p [Random, []][0].new_seed.class
p [Random, []][0].bytes(3).length
