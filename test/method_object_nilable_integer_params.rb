# A Method on a nil Integer keeps the keyword and the location the facts of nil have.
v = "a".rindex("/")
p v.method(:clone).parameters, v.method(:clone).arity, v.method(:clone), v.method(:class), v.method(:frozen?)
p [1, "a", :b].map { |x| x.method(:class).inspect }, String.method(:class)
