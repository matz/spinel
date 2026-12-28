# A === a method defines: before the method has run, a `when` asks Object's.
class Any
  attr_reader :n
  def initialize(n) = @n = n
end
def widen = Any.class_eval { def ===(other) = other == :any }
def ask(s, t) = [s === t, s === :any, (case :any when s then 1 else 2 end), (case s when s then 1 else 2 end)]
s = Any.new(1)
t = Any.new(1)
p ask(s, t)
widen
p ask(s, t)
