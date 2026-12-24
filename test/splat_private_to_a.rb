# a splat calls a to_a the class made private or protected; a call by name still raises
class P; private def to_a = [:p]; end
class Q; protected def to_a = [:q]; end
class T < Time
  private def to_a = [:t]
end
def f(*v) = v
def g(v) = (yield(*v))
def h(v) = (return *v)
x = [P.new, 1][0]
t = T.at(2)
p [*P.new], [*Q.new], [*x], [*t]
p f(*P.new), f(0, *Q.new, 1), f(*t), f(*x)
a, b = *P.new
p a, b
p g(P.new) { |v| v }, h(t)
case :q
when *Q.new then p :hit
end
class B; def initialize(v) = (@v = v); attr_reader :v; end
p B.new(*P.new).v
p Array(Q.new)
def t
  yield
rescue NoMethodError => e
  e.message
end
p t { P.new.to_a }, t { Q.new.to_a }, t { T.at(2).to_a }
