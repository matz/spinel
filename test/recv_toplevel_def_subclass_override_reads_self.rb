# A public top-level def that reads self lives on Object; on a receiver
# declared as Base a subclass's own method still answers first.
def kind = self.class.name
public :kind
class Base; end
class Ints < Base; def kind = [1, 2]; end
#: (Base) -> void
def go(x)
  p x.kind
end
go(Ints.new)
go(Base.new)
