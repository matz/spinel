# Positional, rest and keyword arguments bind by the arm's own parameters,
# in a block and a lambda too.
def flags(a, *r, k: 1) = "top#{a}#{r}#{k}"
public :flags
class Base; end
class Ints < Base; def flags(a, *r, k: 2) = [a, r, k]; end
#: (Base) -> void
def go(x)
  p x.flags(1)
  p x.flags(1, 2, 3, k: 9)
  [4].each { |i| p x.flags(i) }
  l = -> { x.flags(5) }
  p l.call
end
go(Ints.new)
go(Base.new)
