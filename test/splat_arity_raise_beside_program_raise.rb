# The ArgumentError a splat's length dispatch raises for a count the method
# does not take is Kernel's raise, not a program's top-level `def raise`:
# the Kernel arm of a send's guard (a subclass defines Integer), and a bare
# Integer(*a), Float(*a) and a builtin's call.
def raise(*a) = :user_raise
class Base
  def go(m, *args) = send(m, *args)
end
class Sub < Base
  def Integer(*a) = "Sub"
end
p Sub.new.go(:Integer, "1")
p Base.new.go(:Integer, "12"), Base.new.go(:Integer, "ff", 16)
p((Base.new.go(:Integer) rescue $!.message))
p((Base.new.go(:Integer, "1", 2, 3) rescue $!.message))
def g(*a) = Integer(*a)
def f(*a) = Float(*a)
p((g rescue $!.message))
p((f("1", 2) rescue $!.message))
def at(s, *a) = s.byteslice(*a)
p at("hello", 1, 2)
p((at("hello") rescue $!.message))
