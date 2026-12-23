# A method whose last statement is a `return` that can hand back a typed
# Array's index answer that is nil -- that answer, the left of an `&&`, or
# a bare `return` -- answers nil to a bit operation on it, and the
# operation answers as nil does (an_int_nil_sensitive_use keeps it boxed).
def direct(a)
  x = a.size
  return a.index(9) if x > 5
  return a.index(9)
end

def anded(a)
  x = a.size
  return a.index(2) && 1
end

def bare(a)
  return if a.empty?
  return
end

p(direct([1]) | 1)
p(anded([1]) | 4)
p(bare([]) ^ 1)
p(anded([2]) | 4)
