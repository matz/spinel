# bind_call on an UnboundMethod read out of a container (a boxed value):
# the method it holds runs with obj as self, the arguments after obj bound
# to its parameters; obj of another class is CRuby's TypeError, and a value
# that is no UnboundMethod (a String, a bound Method) has no bind_call.
module Greet
  def hi(name, punct: "!") = "hi #{name}#{punct} from #{self.class}"
end
class A
  include Greet
  def z(n = 1) = [:z, self.class, n]
  def w = :w
  def sum(*xs) = xs.sum
  def len(s) = s.length
end
class B < A; end

i = 0
u = [A.instance_method(:z), 1][i]
p u.bind_call(A.new)
p u.bind_call(B.new, 5)
v = [A.instance_method(:w), "s"][i]
p v.bind_call(B.new)
p((u.bind_call(3) rescue [$!.class, $!.message]))
p((v.bind_call(A.new, 1) rescue [$!.class, $!.message]))
x = [A.instance_method(:z), 1][1]
p((x.bind_call(A.new) rescue [$!.class, $!.message]))

h = { a: B.instance_method(:z), b: Greet.instance_method(:hi), c: A.instance_method(:sum), d: "x" }
p h[:a].bind_call(A.new, 2)
p h[:b].bind_call(B.new, "bob")
p h[:b].bind_call(A.new, "amy", punct: "?")
p h[:c].bind_call(A.new, 1, 2, 3)
p((h[:d].bind_call(A.new) rescue [$!.class, $!.message]))
m = [A.new.method(:z), 1][0]
p((m.bind_call(A.new) rescue [$!.class, $!.message]))
l = [A.instance_method(:len), nil][0]
p l.bind_call(B.new, "four")
p l.bind_call(B.new, [1, 2])
p [A.instance_method(:w), A.instance_method(:z)].map { |um| um.bind_call(B.new) }
