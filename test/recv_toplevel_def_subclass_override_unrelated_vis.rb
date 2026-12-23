# A visibility word for the name in a class off the receiver's chains, or in
# a module only such a class includes, leaves the subclass's own method to
# answer on a receiver declared as Base.
def kind = "top"
public :kind
class Base; end
class Ints < Base; def kind = [1, 2]; end
class Strs < Base; def kind = "s"; end
class Other; def kind = 0; private :kind; end
module U; def kind = :u; private :kind; end
class Far; include U; end
#: (Base) -> void
def go(x)
  p x.kind
end
[Ints.new, Strs.new, Base.new].each { |o| go(o) }
