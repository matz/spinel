# a nil in a gap of a numeric Array binds as nil, and NilClass matches it

def gaps
  a = [1, 2]
  a[4] = 5
  case a
  in [_, _, m, *] then p m, m.nil?, m.class
  end
  case a
  in [p1, _, x, *, y] then p p1, x, y
  end
  case a
  in [*, q, r] then p q, r
  end
  case a
  in [_, _, NilClass => n, *] then p n
  else p :no
  end
  case a
  in [_, _, Integer => i, *] then p i
  else p :no
  end
  a => [_, _, Object => o, *]
  p o
end
gaps

def floats
  f = [1.5]
  f[3] = 2.5
  case f
  in [_, g, *] then p g, g.nil?
  end
  case f
  in [*, h, _] then p h
  end
  case f
  in [_, NilClass => k, *] then p k
  else p :no
  end
end
floats
