# Each name of a chained capture widens a parameter it binds.

def whole(x, z, y)
  case y
  in Integer => x => z then p x, z
  end
end
whole(1.5, "a", 1)

def arrow(x, z, y)
  y => Integer => x => z
  p x, z
end
arrow("a", 1.5, 1)

def hash_value(a, b, h)
  case h
  in {k: Integer => a => b} then p a, b
  end
end
hash_value("a", 1.5, {k: 2})

def elems(a, b, c, d, y)
  case y
  in [Integer => a => b, *, Integer => c => d] then p a, b, c, d
  end
end
elems("a", 1.5, :s, nil, [1, 2, 3])

def with_nil(a, b, y)
  case y
  in Integer | nil => a => b then p a, b
  end
end
with_nil(1.5, "a", 1)
with_nil(2.5, "b", nil)

def no_match(a, b, h)
  case h
  in {k: Integer => a => b} then p a, b
  else p a, b
  end
end
no_match(1.5, "a", {k: "s"})

def kwrest(h, **a)
  p a
  case h
  in {k: Integer => a => b} then p a, b
  end
end
kwrest({k: 3}, q: 1)

def kwrest_whole(y, **a)
  p a
  case y
  in Integer => b => a then p a, b
  end
end
kwrest_whole(4, q: 1)

def block
  [[1.5, "a"]].each do |x, z|
    case 1
    in Integer => x => z then p x, z
    end
  end
  f = lambda do |a, b|
    case {k: 5}
    in {k: Integer => a => b} then p a, b
    end
  end
  f.(1.5, "a")
end
block

def find(a, b, y)
  case y
  in [*, Integer => a => b, *] then p a, b
  end
end
find("a", 1.5, [:s, 2])

def post(a, b, y)
  case y
  in [*, String => a => b] then p a, b
  end
end
post(1, 1.5, [1, "z"])

def typed_hash(a, b, c, h)
  case h
  in {k: String => a => b => c} then p a, b, c
  end
end
typed_hash(1, 1.5, :s, {k: "v"})

def around(a, b, y)
  case y
  in [Integer] => a => b then p a, b
  end
end
around("a", 1.5, [3])
