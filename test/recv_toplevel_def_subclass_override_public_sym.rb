# A top-level def made public with `public :m` is Object's public method.
# Called on a receiver declared as Base, whose own chain has no method of
# the name, a subclass's own method answers for an instance of the
# subclass; only a Base instance reaches the top-level def.
def flags = "top"
public :flags
class Base; end
class Ints < Base; def flags = [1, 2]; end
class Pair < Base; def flags = [3]; end
#: (Base) -> void
def go(x)
  p x.flags
end
go(Ints.new)
go(Pair.new)
go(Base.new)
