# A pattern that binds a parameter widens it as an assignment does.

def capture(x, y) = (case y; in Integer => x then p x; end)
capture(1.5, 1)

def capture_str(x, y)
  case y
  in Integer => x then p x
  end
end
capture_str("a", 1)

def bare(x, y)
  case y
  in x then p x
  end
end
bare("a", 1)

# nil, into a slot of another type and into one of the same
def nil_or_int(x, y)
  case y
  in Integer | nil => x then p x
  end
end
nil_or_int(1.5, 1)
nil_or_int(1.5, nil)

def same_type(x, y)
  case y
  in Integer | nil => x then p x
  end
end
same_type(1, 2)
same_type(1, nil)

def only_nil(x, y)
  p x
  case y
  in nil => x then p x
  end
end
only_nil(1.5, nil)

def only_nil_str(x, y)
  p x
  case y
  in nil => x then p x
  end
end
only_nil_str("a", nil)

# an arm that does not match leaves the parameter as it was
def no_match(x, y)
  case y
  in Integer => x if x > 1 then p x
  else p x
  end
end
no_match(1.5, 2)
no_match(2.5, "s")

def arrow(x, y)
  y => Integer => x
  p x
end
arrow(1.5, 1)

def predicate(x, y)
  p x if y in Integer => x
  p x
end
predicate(1.5, 1)

# parts of the subject
def elems(x, z, y)
  case y
  in [x, Integer => z] then p x, z
  end
end
elems(1.5, "s", [1, 2])

def last(x, y)
  case y
  in [*, x] then p x
  end
end
last("s", [1, 2])

def rest(x, y)
  case y
  in [_, *x] then p x
  end
end
rest(1.5, [1, 2])

def find(x, w, y)
  case y
  in [*w, 3 => x, *] then p x, w
  end
end
find("s", 1.5, [1, 3])

def hash(a, x, r, y)
  case y
  in {a:, b: {c: x}, **r} then p a, x, r
  end
end
hash(1.5, "s", 2.5, {a: 1, b: {c: 2}, d: 3})

def keyword(y, x: 1.5)
  case y
  in Integer => x then p x
  end
end
keyword(1)
keyword(2, x: 2.5)

# an object of another class
class A; def n = "a"; end
class C; def n = "c"; end
def object(x, y)
  case y
  in C => x then puts x.n
  end
end
object(A.new, C.new)

# a lambda's parameter
f = ->(x, y) { case y; in Integer => x then p x; end; x }
p f.call(1.5, 1)
p f.parameters
g = ->(x, y) { case y; in Integer => x then p x; end }
g.call("s", 1)

# a parameter whose pattern binds its own type is as it was
def own(x, y)
  case y
  in Float => x then p x + 1
  end
end
own(1.5, 2.5)

# a local beside a parameter
def local(y)
  x = "q"
  case y
  in [Integer => x, *] then p x
  end
  p x
end
local([1, 2])

# a keyword rest: the call passes its Hash, and the pattern binds the slot
def kwrest_splat(y, **x)
  case y
  in [Integer, *x] then p x
  else p x
  end
end
kwrest_splat(5, k: 1)
kwrest_splat([1, 2, "b"], k: 1)
kwrest_splat([1])

def kwrest_first(y, **x)
  case y
  in [a, *x] then p a, x
  else p x
  end
end
kwrest_first([1, 2], k: 1)
kwrest_first(nil, k: 1)

def kwrest_whole(y, **x)
  case y
  in Integer => x then p x
  else p x
  end
end
kwrest_whole(5, k: 1)
kwrest_whole("s", k: 1)

# a `**x` a pattern binds keeps the keys of the call, of whatever class
def rest_keys(y, **x)
  case y
  in [Integer, *x] then p x
  in {k: x} then p x
  else p x
  end
end
mixed = {"s" => 1, k: 2}
with_default = Hash.new(7)
with_default[:z] = 1
rest_keys("str", "s" => 1, k: 2)
rest_keys("str", **mixed)
rest_keys("str", 1 => 2, nil => 3)
rest_keys("str", **with_default)
rest_keys("str", **{})
rest_keys("str", **nil)
rest_keys([1, :b], "s" => 1)
rest_keys({k: 3}, "s" => 1)
def rest_forward(y, **x)
  rest_keys(y, **x)
  case y
  in String => x then p x
  else p x
  end
end
def rest_all(...) = rest_keys(...)
rest_forward("str", "s" => 1, u: 2)
rest_forward(5, "s" => 1)
rest_all("str", "s" => 1, u: 2)
class RestBase; def go(y, **x); case y; in Integer => x then p x; else p x; end; end; end
class RestSub < RestBase; def go(y, **x) = super; end
RestSub.new.go(1, "s" => 1)
RestSub.new.go("str", "s" => 1, u: 2)
p method(:rest_keys).parameters
# a nil in a gap of a numeric Array
def gap(x, a)
  case a
  in [_, x, *] then p x
  end
  x
end
ints = [1]
ints[3] = 4
p gap(7, ints), gap(8, [1, 2])
