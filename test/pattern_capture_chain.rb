# `P => a => b` binds each name, and P binds its own

def whole
  case 5
  in Integer => c => d => e
    p c + 1, d, e
  end
  p(case 5
    in Integer => q => r then q + r
    end)
  5 => Object => t => u
  p t, u
  if 3 in Integer => v => w
    p v, w
  end
  case "s"
  in String => m => n if m == "s"
    p m, n
  end
end
whole

def arrays
  case [1, 2]
  in [Integer => x => y, *] => z => w
    p x, y, z, w
  end
  case [[1], 2]
  in [[*] => j => l, _]
    p j, l
  end
  case [1, 2, 3]
  in [*, 2 => i, *] => h => k
    p i, h, k
  end
end
arrays

def strings
  case ["a", "b", "c"]
  in [String => a => b, *rest, String => c => d]
    p a, b, rest, c, d
  end
  s = +"x"
  case s
  in String => e => f
    e << "1"
    f << "2"
    p s, e, f
  end
end
strings

def hashes
  case {k: 1}
  in {k:} => g => h
    p k, g, h
  end
  case {k: 1, l: 2}
  in {k: Integer => m => n => o, l: q => r}
    p m + 1, n, o, q, r
  end
  case {k: +"z"}
  in {k: String => s => t} => hh
    s << "1"
    p hh, s, t
  end
end
hashes

class Pair
  def deconstruct = [1, 2]
  def deconstruct_keys(_) = {x: 9}
  def inspect = "Pair"
end

def objects
  case Pair.new
  in [a, b] => c => d
    p a, b, c, d
  end
  case Pair.new
  in {x: Integer => e => f} => g => h
    p e, f, g, h
  end
  case Pair.new
  in Pair(x:) => i => j
    p x, i, j
  end
end
objects
