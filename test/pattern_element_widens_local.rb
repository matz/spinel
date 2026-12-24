# a local an Array pattern's element binds widens to the element's kind

def required
  case 5
  in Integer => a then p a
  end
  case ["x", "y"]
  in [String => a, *] then p a
  end
end
required

def post
  case 5
  in Integer => a then p a
  end
  case ["x", "y"]
  in [*, String => a] then p a
  end
  case ["x", "y"]
  in [*, a] then p a
  end
end
post

def other_kinds
  b = 1
  case [1.5, 2.5]
  in [Float => b, _] then p b
  end
  c = 1
  case [[1], [2]]
  in [Array => c, _] then p c
  end
  d = 1
  case ["x", 2]
  in [String => d, _] then p d
  end
  p b, c, d
end
other_kinds
