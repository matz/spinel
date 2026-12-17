# A Hash store through a local that a later write of a scalar call or
# constant (never run) boxed widens the Hash its literal built.
h = {"n" => 1}
h["a"] = "s"
p h
h = Float::NAN if ARGV.size > 99
g = {"n" => 1}
g["b"] = :sym
p g
g = 0.0 / 0 if ARGV.size > 99
k = {"n" => 1}
k["c"] = [1]
p k
k = 3.size if ARGV.size > 99
