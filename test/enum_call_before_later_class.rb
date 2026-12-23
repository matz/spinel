# A boxed value calls a method of Enumerable before a class that includes it is
# defined. The compiler asks the value for each such class of the program;
# asking for one not defined yet raised "uninitialized constant", though no
# value can be an instance of it.
def m(v) = v.method(:to_s).call.size
def z(v) = v.lazy.map { |x| x + 1 }.first(1)
def g(v) = v.each_slice(1) { |x| p x }
def e(v) = v.to_a
def r(v, n) = v.public_send(n)
def u(v) = v.sum { |x| x } + v.min
p m([1]), m("ab"), z([1]), z(1..3)
g([3]); g(1..1)
p e({ a: 1 }), r([1, 2], :to_a), u([3, 4])
if ARGV.empty?
  class Later
    include Enumerable
    def initialize(*xs) = @xs = xs
    def each(&b) = @xs.each(&b)
    def to_s = "later!"
  end
  class LaterA < Array
    def each = yield(9)
  end
  class LaterH < Hash
    def each = yield([1, 2])
  end
end
l = Later.new(4, 5)
p m(l), z(l), e(l), r(l, :to_a), u(l)
g(l)
p e(LaterA.new), e(LaterH.new)
