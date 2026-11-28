# `b.call&.then { |y| }` in a method with a `&b` block whose block answers an
# Integer or a Float, also through a local: the then block's parameter is
# looked up by its own name inside the inlined method, so its nil-holding
# slot is bound as one. The C assigned the plain value and did not build.
def g(&b)
  b.call&.then { |y| y }
end
p g { 1 }
def h(&b)
  x = b.call
  x&.then { |y| y * 2 }
end
p h { 2.5 }
def k(n) = n > 0 ? g { n } : g { nil }
p k(1)
p k(0)
p g { 1 }
