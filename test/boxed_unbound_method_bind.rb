# bind on an UnboundMethod read out of a container (a boxed value), and
# bind_call / bind of a method that takes a block: the Method answers as
# CRuby's, the block reaching the method.
module Greet
  def hi(name) = "hi #{name} from #{self.class}"
end
class A
  include Greet
  def z(n = 1) = [:z, self.class, n]
  def blk(a) = yield(a) + 1
  def each_twice = [yield(1), yield(2)]
end
class B < A; end

i = 0
u = [A.instance_method(:z), 1][i]
m = u.bind(B.new)
p m.call(4), m.owner, m.receiver.class, m.name, m.arity
p((u.bind(3) rescue [$!.class, $!.message]))
p(([1, 2][0].bind(A.new) rescue [$!.class, $!.message]))
g = { g: Greet.instance_method(:hi) }[:g]
p g.bind(B.new).call("bo")

b = [A.instance_method(:blk), 1][i]
p b.bind_call(A.new, 5) { |x| x * 10 }
p b.bind(B.new).call(2) { |x| x + 100 }
t = A.instance_method(:each_twice)
p t.bind_call(A.new) { |x| x * 3 }
p [t, 0][0].bind_call(B.new) { |x| -x }
p [t, 0][0].bind(A.new).call { |x| x.to_s }
