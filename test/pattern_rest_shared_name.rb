# One name bound by an array pattern's *rest and a hash pattern's **rest:
# each arm binds its own kind (an Array, a Hash)
def m(v)
  case v
  in [_, *rest] then "arr #{rest}"
  in {k: _, **rest} then "hash #{rest.inspect} #{rest.class}"
  end
end
puts m([1, 2, 3])
puts m({k: 1, j: 2})

def m2(v)
  case v
  in {k: _, **rest} then "hash #{rest.inspect} #{rest.class}"
  in [_, *rest] then "arr #{rest.inspect} #{rest.class}"
  end
end
puts m2([1, 2, 3])
puts m2({k: 1, j: 2})

def s(y)
  case y
  in [*rest] then rest.sum
  in {**rest} then rest.values.sum
  end
end
puts s([1, 2, 3])
puts s({a: 4, b: 5})

def f(v)
  case v
  in [*, 3, *post] then "find #{post.inspect}"
  in {k: _, **post} then "hash #{post.inspect} #{post.class}"
  end
end
puts f([1, 3, 5, 6])
puts f({k: 1, z: 9})

def c(v)
  case v
  in [*rest] then "arr #{rest.inspect}"
  in Hash => rest then "cap #{rest.inspect} #{rest.class}"
  end
end
puts c([7, 8])
puts c({q: 1})

def n(v)
  case v
  in [[_, *rest]] then "narr #{rest.inspect}"
  in {a: {**rest}} then "nhash #{rest.inspect} #{rest.class}"
  end
end
puts n([[1, 2, 3]])
puts n({a: {x: 1}})

def r(v)
  v => {k:, **rest}
  rest
end
p r({k: 1, j: 2})
x = [1, 2]
h = {k: 1, j: 2}
case h
in [*w] then p w
in {k: _, **w} then p w, w.class
end
a = [1, 2]
a => [_, *r]
p r
h = {k: 1, j: 2}
h => {k:, **r}
p r, r.class
P = Struct.new(:x, :y)
def g(v)
  case v
  in [_, *rest] then p rest
  in {x: _, **rest} then p rest, rest.class
  end
end
g(P.new(1, 2))
g([4, 5, 6])
def q(v)
  case v
  in {k: _, **rest} if rest.size > 0 then p rest.keys
  in [*rest] if rest.size > 1 then p rest.first
  else p :none
  end
end
q({k: 1, z: 2}); q([8, 9]); q(1)
