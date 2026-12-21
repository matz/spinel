# `&.` on a receiver declared as Base or nil: nil answers nil, a subclass
# its own method, a Base the top-level def.
def flags = "top"
public :flags
class Base; end
class Ints < Base; def flags = [1, 2]; end
#: (Base?) -> void
def go(x)
  p x&.flags
end
go(Ints.new)
go(Base.new)
go(nil)
