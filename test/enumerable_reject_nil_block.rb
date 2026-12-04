# Enumerable#reject on a program class must still run a block whose value is
# always nil (its side effects happen) and handle a nullable Integer block
# returning nil on some or all elements. Unary `!` on any nil-typed expression
# must also keep its receiver's side effects.
class Pair
  include Enumerable
  def each
    yield 1
    yield 2
  end
end

class Mixed
  include Enumerable
  def each
    yield 1
    yield 10
    yield 2
    yield 20
  end
end

p Pair.new.reject { |x| puts "block #{x}" }

n = 0
r = Pair.new.reject { |x| n += x; nil }
p r, n

p Pair.new.reject { |x| print "b#{x} " }

m = 0
p Mixed.new.reject { |x| m += x if x > 5 }, m

log = []
def touch(log, v)
  log << v
  nil
end
p !touch(log, :a), !puts("direct"), log
