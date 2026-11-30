# A find pattern's leading and trailing rests bind into locals an arm
# also writes a value of another kind to.
case [0, 1, 2, 3]
in [*pre, 2, *post]
  pre = nil if ARGV.size > 99
  p pre
  p post
end
case ["a", "b", "c"]
in [*h, "b", *t]
  t = 5 if ARGV.size > 99
  p h, t
end
v = [1, "x", :s]
v = nil if ARGV.size > 99
case v
in [*a, String, *z]
  a = "no" if ARGV.size > 99
  p a, z
end
