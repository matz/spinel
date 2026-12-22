# A method the program adds to Object, called on a receiver declared as
# Base: a subclass's own method of the name answers for an instance of
# the subclass, with its own parameters.
class Object; def greet(n = 1) = "obj#{n}"; end
class Base; end
class Num < Base; def greet(n = 2) = n * 100; end
class Sym < Base; def greet(n = 3) = :sym; end
#: (Base) -> void
def go(x)
  p x.greet
  p x.greet(9)
end
[Base.new, Num.new, Sym.new].each { |o| go(o) }
