def keep(&block) = block

class Scale
  def initialize(n) = @n = n
  def apply(x) = x * @n
end

sym = keep(&:upcase)
meth = Scale.new(3).method(:apply).to_proc
curried = ->(x, y) { x + y }.curry[5]
composed = meth >> curried
lookup = { a: 7 }.to_proc
literal = keep { |x| x + 1 }
GC.start
p sym.call("abc"), ["x", "y"].map(&sym.dup)
p meth.call(4), meth.arity, meth.parameters
p curried.call(2), composed.call(4), lookup.call(:a)
p literal.call(3), literal.lambda?, literal.arity, literal.source_location.last
