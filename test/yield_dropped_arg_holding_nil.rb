# An argument no block parameter takes is evaluated, and is not converted:
# one that holds nil raises nothing.
def int_or_nil
  n = nil
  n = 1 if ARGV.size > 5
  yield("s", n)
end
p int_or_nil { |q| q }
p int_or_nil { }

def float_or_nil
  f = nil
  f = 1.5 if ARGV.size > 5
  yield("s", f, f)
end
p float_or_nil { |q| q }

def from_ivar
  @n = 1 if ARGV.size > 5
  yield(:a, @n)
end
p from_ivar { |q| q }

def from_call(h) = yield(h.size, h[:missing])
p from_call({ a: 1 }) { |q| q }

def nothing_bound
  n = nil
  n = 1 if ARGV.size > 5
  yield n
  :done
end
p nothing_bound { }

# the value's side effect still happens
def effects
  seen = []
  r = yield(:x, seen << 1, seen.index(9))
  p seen
  r
end
p effects { |q| q }
