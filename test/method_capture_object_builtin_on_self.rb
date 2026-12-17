# method(:inspect) and its kin, Object's builtin methods, captured on an
# implicit self in a lambda or a def, and on an object of the program's.
-> { p method(:inspect).call }.call
def f = method(:inspect).call
p f
m = -> { method(:inspect) }
p m.call.call
-> { p method(:to_s).call }.call
p method(:frozen?).call
-> { p method(:frozen?).call }.call
class Foo
  def g = method(:inspect).call.start_with?("#<Foo")
  def h = -> { method(:to_s).call.start_with?("#<Foo") }.call
end
p Foo.new.g, Foo.new.h
p Foo.new.method(:inspect).call.start_with?("#<Foo")
class Bar
  def inspect = "bar!"
  def g = method(:inspect).call
end
p Bar.new.g, Bar.new.method(:inspect).call
b = Bar.new
p b.method(:to_s).call.start_with?("#<Bar"), b.method(:frozen?).call
p Foo.new.method(:inspect).arity, Foo.new.method(:inspect).owner
